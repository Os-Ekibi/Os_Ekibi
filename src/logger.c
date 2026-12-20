/*
 * logger.c
 * Thread güvenli ve iki modlu loglama kodları.
 *
 * Birden çok thread aynı anda ekrana veya dosyaya yazarsa satırlar karışıyor.
 * Tüm yazma işlemlerini tek bir log kilidi altında toplayarak bunu önlüyoruz.
 * Dosya yolu verilmeyen çalıştırmalarda her satır doğrudan ekrana gidiyor.
 * Dosya yolu verildiğinde detaylar dosyaya yazılıyor ve ekranda özetler kalıyor.
 *
 * B241210058 1-A Mehmet Efe ÖZSABAN
 */
#include "logger.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>

#include "common/utils.h"

// Sadece bu dosyada kullanılan log durum değişkenleri
static pthread_mutex_t log_kilidi;
static FILE *log_dosyasi = NULL;
static int ozet_mod = 0;
static int log_acik = 0;

// Log kilidini başlatır ve dosya yolu geldiyse özet mod dosyasını açar.
// Her şey sorunsuz açılırsa 0 döner.
// Kilit veya dosya açılamazsa -1 döner.
int log_baslat(const char *dosya_yolu)
{
    if (pthread_mutex_init(&log_kilidi, NULL) != 0) {
        fprintf(stderr, "HATA: log kilidi başlatılamadı\n");
        return -1;
    }

    // dosya yolu boş değilse ayrıntılı olayları o dosyaya yönlendiriyoruz
    if (dosya_yolu && dosya_yolu[0] != '\0') {
        log_dosyasi = fopen(dosya_yolu, "w");
        if (!log_dosyasi) {
            pthread_mutex_destroy(&log_kilidi);
            return -1;
        }
        ozet_mod = 1;
    } else {
        log_dosyasi = NULL;
        ozet_mod = 0;
    }

    log_acik = 1;
    return 0;
}

// Mesajı hazırlayıp başına geçen saniyeyi ve thread adını ekler.
// Kilit altında ekrana veya dosyaya yazar.
// onemli değeri 1 ise özet modda bile ekrana mutlaka basılır.
static void satir_yaz(const char *kimlik, int onemli, const char *bicim, va_list ap)
{
    char mesaj[512];
    const char *etiket = kimlik ? kimlik : "SYS";

    // log modülü henüz açılmadıysa veya kapandıysa işlem yapmıyoruz
    if (!log_acik)
        return;

    // kilit beklerken zaman kaymaması için metni ve zamanı kilitten önce alıyoruz
    vsnprintf(mesaj, sizeof(mesaj), bicim, ap);
    double zaman_sn = simdi_ms() / 1000.0;

    if (pthread_mutex_lock(&log_kilidi) != 0)
        return;

    // deney hızını düşürmemek için dosya yazımında her satırda fflush yapmıyoruz
    if (ozet_mod && log_dosyasi)
        fprintf(log_dosyasi, "[%8.3f] %-4s | %s\n", zaman_sn, etiket, mesaj);

    // ayrıntılı modda her satır ekrana gider
    // özet modda ise sadece önemli satırlar ekrana basılır
    if (!ozet_mod || onemli) {
        fprintf(stdout, "[%8.3f] %-4s | %s\n", zaman_sn, etiket, mesaj);
        fflush(stdout);
    }

    pthread_mutex_unlock(&log_kilidi);
}

// Üretim tüketim kilit alma ve bekleme olaylarını normal log olarak yazar.
void log_yaz(const char *kimlik, const char *bicim, ...)
{
    va_list ap;

    va_start(ap, bicim);
    satir_yaz(kimlik, 0, bicim, ap);
    va_end(ap);
}

// Kilitlenme ve durum özetlerini her iki modda da ekrana çıkacak şekilde yazar.
void log_onemli(const char *kimlik, const char *bicim, ...)
{
    va_list ap;

    va_start(ap, bicim);
    satir_yaz(kimlik, 1, bicim, ap);
    va_end(ap);
}

// Programın sonunda tüm threadler kapandıktan sonra çağrılır.
// Açık log dosyasını kapatır ve log kilidini siler.
void log_kapat(void)
{
    if (!log_acik)
        return;

    if (pthread_mutex_lock(&log_kilidi) == 0) {
        log_acik = 0;
        if (log_dosyasi) {
            fflush(log_dosyasi);
            fclose(log_dosyasi);
            log_dosyasi = NULL;
        }
        pthread_mutex_unlock(&log_kilidi);
    }

    pthread_mutex_destroy(&log_kilidi);
    ozet_mod = 0;
}