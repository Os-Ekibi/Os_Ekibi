/*
 * main.c
 * Programın başladığı yer, thread'leri burda başlatıp burda bekliyoruz.
 *
 * Önce config dosyasını okuyup ekrana yazıyoruz. Sonra log, tampon, metrik
 * ve kilitlenme kısımlarını hazırlıyoruz. Ardından config deki her üretici ve
 * tüketici için bir thread açıyoruz, bunlara ek olarak kilitlenmeleri takip
 * eden bir izleyici thread daha açıyoruz.
 * Ana thread t saniye boyunca bekliyor ve 5 saniyede bir durum yazdırıyor,
 * Ctrl+C ye basılırsa beklemeyi erken bitiriyor.
 * En son bütün thread'leri durdurup özeti yazdırıyoruz. Tamponlar için
 * ayırdığımız belleği, mutexleri ve koşul değişkenlerini temizleyip log
 * dosyasını da kapatıyoruz.
 *
 * Kullanımı: ./bin/simulasyon config_dosyasi [log_dosyasi]
 * Log dosyası verilmezse her olay ekrana basılıyor. Verilirse olaylar dosyaya,
 * özetler ekrana gidiyor. Deneylerde ikinci yolu kullandık çünkü ekrana çok
 * satır basınca program yavaşlıyor ve ölçümler bozuluyor.
 *
 * B241210074 1-A İlhan DALÇEK
 */
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "common/utils.h"
#include "config.h"
#include "consumer.h"
#include "deadlock.h"
#include "deadlock_scenario.h"
#include "logger.h"
#include "metrics.h"
#include "producer.h"
#include "sistem.h"
#include "sync.h"

// sistem.h de extern ile bildirdiğimiz ortak değişkenler burda tanımlanıyor
Ayarlar g_ayarlar;
Tampon g_tamponlar[MAKS_TAMPON];
atomic_int g_calisiyor = 0;

// Ctrl+C gelince 1 oluyor. Sinyal fonksiyonunun içinde sadece böyle bir bayrak
// değiştirmek güvenli olduğu için asıl kapanışı ana döngüde yapıyoruz.
static volatile sig_atomic_t ctrl_c = 0;

static void ctrl_c_geldi(int sinyal)
{
    (void)sinyal;
    ctrl_c = 1;
}

// config deki her tampon için yer açıyor, mutex ve koşul değişkenlerini
// hazırlıyor. Biri açılamazsa öncekileri geri verip -1 dönüyor.
static int tamponlari_hazirla(void)
{
    for (int i = 0; i < g_ayarlar.tampon_sayisi; i++) {
        TamponAyar *t = &g_ayarlar.tamponlar[i];
        if (tampon_olustur(&g_tamponlar[i], t->ad, t->kapasite, i) != 0) {
            fprintf(stderr, "HATA: %c tamponu oluşturulamadı\n", t->ad);
            while (--i >= 0)
                tampon_yok_et(&g_tamponlar[i]);
            return -1;
        }
    }
    return 0;
}

// Her thread'i türüne göre doğru fonksiyonla başlatıyor ve kaç tanesini
// başlatabildiğini dönüyor. Hepsi başladıysa bu sayı thread_sayisi oluyor.
// Biri başlamazsa orda duruyor ve o ana kadar başlayanların sayısını dönüyor,
// main de sadece onları join ile bekliyor.
static int threadleri_baslat(pthread_t *idler, ThreadBaglam *bilgiler)
{
    for (int i = 0; i < g_ayarlar.thread_sayisi; i++) {
        void *(*fonk)(void *);

        bilgiler[i].no = i;
        bilgiler[i].ayar = &g_ayarlar.threadler[i];

        if (bilgiler[i].ayar->tur == TUR_URETICI)
            fonk = uretici_calis;
        else if (bilgiler[i].ayar->tur == TUR_TUKETICI)
            fonk = tuketici_calis;
        else
            fonk = iki_kilitli_calis;

        int hata = pthread_create(&idler[i], NULL, fonk, &bilgiler[i]);
        if (hata) {
            fprintf(stderr, "HATA: %s başlatılamadı: %s\n", bilgiler[i].ayar->id, strerror(hata));
            return i;
        }
    }
    return g_ayarlar.thread_sayisi;
}

// Süre dolana ya da Ctrl+C gelene kadar ana thread burda bekliyor. 100 ms de
// bir uyanıp süreye ve Ctrl+C ye bakıyor, 5 saniyede bir de durum satırı
// yazdırıyor. Ana thread bu sırada hiç kilit tutmuyor.
static void sure_bitene_kadar_bekle(double baslangic)
{
    double bitis = baslangic + g_ayarlar.sure_sn * 1000.0;
    double sonraki_durum = baslangic + 5000;

    while (1) {
        double simdi = simdi_ms();

        if (simdi >= bitis) {
            log_onemli("ANA", "süre doldu, kapanıyor");
            return;
        }
        if (ctrl_c) {
            log_onemli("ANA", "Ctrl+C alındı, kapanıyor");
            return;
        }
        if (simdi >= sonraki_durum) {
            metrik_durum_yaz();
            sonraki_durum += 5000;
        }

        // bitişe 100 ms den az kaldıysa tam bitişte uyanacak kadar uyuyoruz
        uyu_ms(bitis - simdi < 100 ? (int)(bitis - simdi) + 1 : 100);
    }
}

int main(int argc, char *argv[])
{
    // config dosyası şart, log dosyası verilmeyebilir
    if (argc < 2 || argc > 3) {
        fprintf(stderr, "Kullanım: %s <yapılandırma dosyası> [log dosyası]\n", argv[0]);
        return 1;
    }

    zaman_baslat();

    // önce config okunuyor, hata varsa ayarlari_oku satır numarasıyla yazıyor
    if (ayarlari_oku(argv[1], &g_ayarlar) != 0)
        return 1;
    ayarlari_yazdir(&g_ayarlar);

    // log, tampon, metrik ve kilitlenme kısımlarını hazırlıyoruz
    const char *log_dosyasi = argc == 3 ? argv[2] : NULL;
    if (log_baslat(log_dosyasi) != 0) {
        fprintf(stderr, "HATA: log dosyası açılamadı: %s\n", log_dosyasi ? log_dosyasi : "-");
        return 1;
    }
    if (tamponlari_hazirla() != 0) {
        log_kapat();
        return 1;
    }
    metrik_baslat(g_ayarlar.thread_sayisi);
    dl_baslat(g_ayarlar.thread_sayisi, g_ayarlar.tampon_sayisi);

    // Ctrl+C programı direkt öldürmesin, sadece bayrağı kaldırsın
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = ctrl_c_geldi;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);

    // thread'ler ve kilitlenme izleyicisi
    pthread_t idler[MAKS_THREAD];
    ThreadBaglam bilgiler[MAKS_THREAD];
    pthread_t izleyici;
    int izleyici_var = 0;

    // bayrağı thread'lerden önce 1 yapıyoruz yoksa döngülerine hiç giremezler
    atomic_store(&g_calisiyor, 1);
    double baslangic = simdi_ms();

    int baslayan = threadleri_baslat(idler, bilgiler);
    if (baslayan == g_ayarlar.thread_sayisi) {
        int hata = pthread_create(&izleyici, NULL, dl_izleyici_calis, NULL);
        if (hata)
            fprintf(stderr, "HATA: kilitlenme izleyicisi başlatılamadı: %s\n", strerror(hata));
        else
            izleyici_var = 1;
    }
    int hepsi_basladi = baslayan == g_ayarlar.thread_sayisi && izleyici_var;

    // süre boyunca bekliyoruz, bir şey başlamadıysa hiç beklemeden kapatıyoruz
    if (hepsi_basladi) {
        log_onemli("ANA", "%d thread başladı, süre %d sn", baslayan, g_ayarlar.sure_sn);
        sure_bitene_kadar_bekle(baslangic);
    }
    double gecen_sure = (simdi_ms() - baslangic) / 1000.0;

    // kapanış. Önce bayrağı 0 yapıyoruz, sonra dolu ya da boş tamponda bekleyen
    // thread'leri uyandırıyoruz. Uyanan thread bayrağın 0 olduğunu görüp
    // döngüden çıkıyor. Ters sırada yapsaydık uyanan thread bayrağı hala 1
    // görüp tekrar beklemeye girebilirdi.
    atomic_store(&g_calisiyor, 0);
    tum_bekleyenleri_uyandir();

    for (int i = 0; i < baslayan; i++)
        pthread_join(idler[i], NULL);
    if (izleyici_var)
        pthread_join(izleyici, NULL);

    // özeti bütün thread'ler bittikten sonra yazıyoruz, sayaçlar artık değişmiyor
    if (hepsi_basladi)
        metrik_rapor(gecen_sure, dl_kilitlenme_sayisi());
    dl_kapat();
    for (int i = 0; i < g_ayarlar.tampon_sayisi; i++)
        tampon_yok_et(&g_tamponlar[i]);
    log_kapat();

    return hepsi_basladi ? 0 : 1;
}
