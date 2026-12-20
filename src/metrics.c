/*
 * metrics.c
 * Her thread için üretim tüketim kilit bekleme ve bloke ölçüm kodları.
 *
 * Çalışma sırasında 5 saniyede bir anlık durum satırı ekrana basılıyor.
 * Program bitip tüm threadler kapandığında thread performans tablosu hazırlanıyor.
 * Genel özet ile tutarlılık denetimi ve rapor grafikleri için CSV satırı da buradan çıkıyor.
 *
 * B241210058 1-A Mehmet Efe ÖZSABAN
 */
#include "metrics.h"

#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>

#include "common/utils.h"
#include "deadlock.h"
#include "logger.h"
#include "sistem.h"

// Tek bir thread için çalışma boyunca tutulan ölçüm değerleri
typedef struct {
    long uretilen;             // tampona eklediği toplam sayı adedi
    long tuketilen;            // tampondan çıkardığı toplam sayı adedi
    double toplam_bekleme_ms;  // kilit beklerken harcadığı toplam süre
    long bekleme_sayisi;       // ortalama hesabı için tutulan kilit alma adedi
    double toplam_bloke_ms;    // dolu veya boş tamponda bloke kaldığı toplam süre
} ThreadMetrik;

static ThreadMetrik metrikler[MAKS_THREAD];
static int aktif_thread_sayisi = 0;
static pthread_mutex_t metrik_kilidi;
static int metrik_acik = 0;
static struct rusage baslangic_rusage;

// Metrik dizisini sıfırlar ve koruma kilidini açar.
// CPU kullanımını hesaplamak için başlangıç rusage bilgisini kaydeder.
void metrik_baslat(int thread_sayisi)
{
    if (thread_sayisi <= 0 || thread_sayisi > MAKS_THREAD)
        hata_cik("geçersiz thread sayısı");

    if (pthread_mutex_init(&metrik_kilidi, NULL) != 0)
        hata_cik("metrik kilidi başlatılamadı");

    memset(metrikler, 0, sizeof(metrikler));
    aktif_thread_sayisi = thread_sayisi;

    // bitişteki CPU süresiyle farkını bulmak için başlangıç ölçümünü alıyoruz
    getrusage(RUSAGE_SELF, &baslangic_rusage);
    metrik_acik = 1;
}

// Verilen threadin tampona eklediği öğe sayacını kilit altında bir artırır.
void metrik_uretildi(int thread_no)
{
    if (!metrik_acik || thread_no < 0 || thread_no >= aktif_thread_sayisi)
        return;

    if (pthread_mutex_lock(&metrik_kilidi) == 0) {
        metrikler[thread_no].uretilen++;
        pthread_mutex_unlock(&metrik_kilidi);
    }
}

// Verilen threadin tampondan çıkardığı öğe sayacını kilit altında bir artırır.
void metrik_tuketildi(int thread_no)
{
    if (!metrik_acik || thread_no < 0 || thread_no >= aktif_thread_sayisi)
        return;

    if (pthread_mutex_lock(&metrik_kilidi) == 0) {
        metrikler[thread_no].tuketilen++;
        pthread_mutex_unlock(&metrik_kilidi);
    }
}

// Threadin kilit beklerken geçirdiği süreyi toplama ekler ve kilit sayacını artırır.
void metrik_bekleme(int thread_no, double ms)
{
    if (!metrik_acik || thread_no < 0 || thread_no >= aktif_thread_sayisi || ms < 0.0)
        return;

    if (pthread_mutex_lock(&metrik_kilidi) == 0) {
        metrikler[thread_no].toplam_bekleme_ms += ms;
        metrikler[thread_no].bekleme_sayisi++;
        pthread_mutex_unlock(&metrik_kilidi);
    }
}

// Koşul değişkeninde dolu veya boş tampon yüzünden beklenen süreyi toplama ekler.
void metrik_bloke(int thread_no, double ms)
{
    if (!metrik_acik || thread_no < 0 || thread_no >= aktif_thread_sayisi || ms < 0.0)
        return;

    if (pthread_mutex_lock(&metrik_kilidi) == 0) {
        metrikler[thread_no].toplam_bloke_ms += ms;
        pthread_mutex_unlock(&metrik_kilidi);
    }
}

// Ana thread tarafından 5 saniyede bir çağrılır.
// O ana kadar toplam üretilen ile tüketilen sayıyı ve tampon doluluklarını yazar.
// Kilitlenme anında ana thread takılmasın diye tampon okurken trylock kullanıyoruz.
void metrik_durum_yaz(void)
{
    long top_uretilen = 0;
    long top_tuketilen = 0;
    char tampon_metni[256];
    size_t konum = 0;

    if (!metrik_acik)
        return;

    // bütün threadlerin üretim ve tüketim toplamlarını kilit altında topluyoruz
    if (pthread_mutex_lock(&metrik_kilidi) == 0) {
        for (int i = 0; i < aktif_thread_sayisi; i++) {
            top_uretilen += metrikler[i].uretilen;
            top_tuketilen += metrikler[i].tuketilen;
        }
        pthread_mutex_unlock(&metrik_kilidi);
    }

    // her tamponun doluluk bilgisini yan yana metin haline getiriyoruz
    tampon_metni[0] = '\0';
    for (int i = 0; i < g_ayarlar.tampon_sayisi; i++) {
        Tampon *t = &g_tamponlar[i];
        int mevcut;

        if (pthread_mutex_trylock(&t->kilit) == 0) {
            mevcut = t->adet;
            pthread_mutex_unlock(&t->kilit);
        } else {
            mevcut = t->adet;
        }

        int yazilan = snprintf(tampon_metni + konum, sizeof(tampon_metni) - konum,
                               "%s%c %d/%d", i > 0 ? ", " : "",
                               t->ad, mevcut, t->kapasite);
        if (yazilan > 0 && konum + (size_t)yazilan < sizeof(tampon_metni))
            konum += (size_t)yazilan;
    }

    log_onemli("ANA", "durum: üretilen %ld, tüketilen %ld, %s, kilitlenme %d",
               top_uretilen, top_tuketilen, tampon_metni, dl_kilitlenme_sayisi());
}

// İki rusage ölçümü arasındaki kullanıcı ve sistem CPU süresini saniye olarak döner.
static double cpu_suresi_sn(const struct rusage *ilk, const struct rusage *son)
{
    double u1 = (double)ilk->ru_utime.tv_sec + (double)ilk->ru_utime.tv_usec / 1000000.0;
    double u2 = (double)son->ru_utime.tv_sec + (double)son->ru_utime.tv_usec / 1000000.0;
    double s1 = (double)ilk->ru_stime.tv_sec + (double)ilk->ru_stime.tv_usec / 1000000.0;
    double s2 = (double)son->ru_stime.tv_sec + (double)son->ru_stime.tv_usec / 1000000.0;

    return (u2 - u1) + (s2 - s1);
}

// Thread türünü rapordaki tabloda düzgün göstermek için Türkçe etikete çevirir.
static const char *tur_etiketi(const ThreadAyar *t)
{
    if (t->tur == TUR_URETICI)
        return "üretici";
    if (t->tur == TUR_IKI_KILITLI)
        return "iki kilitli";
    return t->cikis != YOK ? "zincirli" : "tüketici";
}

// Türkçe karakterler UTF-8 içinde iki bayt tuttuğu için printf hizalaması kayıyor.
// Harflerin sadece ilk baytını sayıp kalan kısmı boşlukla tamamlıyoruz.
static void sutun_yaz(const char *s, int genislik)
{
    int harf = 0;

    for (const unsigned char *p = (const unsigned char *)s; *p; p++)
        if ((*p & 0xC0) != 0x80)
            harf++;
    fputs(s, stdout);
    for (; harf < genislik; harf++)
        putchar(' ');
}

// CSV satırında dosya adı gerekiyor ama ayarlar yapısında bu bilgi tutulmuyor.
// Linux sistemindeki /proc/self/cmdline dosyasından ilk argümanı okuyup dosya adını alıyoruz.
static void yapilandirma_adini_al(char *hedef, size_t boyut)
{
    FILE *f = fopen("/proc/self/cmdline", "r");
    char tampon[512];

    if (!f) {
        snprintf(hedef, boyut, "yapilandirma");
        return;
    }

    size_t n = fread(tampon, 1, sizeof(tampon) - 1, f);
    fclose(f);
    tampon[n] = '\0';

    // cmdline içinde argümanlar sıfır baytıyla ayrıldığı için ikinci argümandan dosya adını çekiyoruz
    size_t ilk_uzunluk = strlen(tampon);
    if (ilk_uzunluk + 1 < n && tampon[ilk_uzunluk + 1] != '\0') {
        const char *yol = tampon + ilk_uzunluk + 1;
        const char *son_slash = strrchr(yol, '/');
        const char *ad = son_slash ? son_slash + 1 : yol;
        snprintf(hedef, boyut, "%s", ad);
    } else {
        snprintf(hedef, boyut, "yapilandirma");
    }
}

// Program bitip tüm threadler sonlandıktan sonra bir kez çağrılır.
// Thread tablosunu genel özeti tutarlılık denetimini ve CSV satırını ekrana basar.
// En sonda da metrik kilidini temizler.
void metrik_rapor(double calisma_suresi_sn, int kilitlenme_sayisi)
{
    struct rusage bitis_rusage;
    char dosya_adi[128];
    long top_uretilen = 0;
    long top_tuketilen = 0;
    long tamponda_kalan = 0;
    double top_bekleme_ms = 0.0;
    long top_bekleme_sayisi = 0;
    double uretici_bekleme_ms = 0.0;
    long uretici_bekleme_sayisi = 0;
    double tuketici_bekleme_ms = 0.0;
    long tuketici_bekleme_sayisi = 0;
    double top_bloke_ms = 0.0;

    if (!metrik_acik)
        return;

    getrusage(RUSAGE_SELF, &bitis_rusage);
    yapilandirma_adini_al(dosya_adi, sizeof(dosya_adi));

    // program çok kısa sürerse sıfıra bölme hatası olmaması için alt sınır koyuyoruz
    double sure_sn = calisma_suresi_sn > 0.001 ? calisma_suresi_sn : 0.001;
    double sure_ms = sure_sn * 1000.0;

    printf("\nThread Performans Tablosu\n\n");
    sutun_yaz("Thread", 8);
    sutun_yaz("Tür", 14);
    sutun_yaz("Üretilen", 10);
    sutun_yaz("Tüketilen", 11);
    sutun_yaz("Ort.Bekl(ms)", 14);
    sutun_yaz("Bloke(ms)", 12);
    printf("Bloke(%%)\n");

    // her threadin satırını yazarken genel toplamları da hesaplıyoruz
    for (int i = 0; i < aktif_thread_sayisi; i++) {
        const ThreadMetrik *m = &metrikler[i];
        const ThreadAyar *ayar = &g_ayarlar.threadler[i];
        double ort_bekleme = m->bekleme_sayisi > 0
                                 ? m->toplam_bekleme_ms / (double)m->bekleme_sayisi
                                 : 0.0;
        double bloke_orani = (m->toplam_bloke_ms / sure_ms) * 100.0;
        if (bloke_orani > 100.0)
            bloke_orani = 100.0;

        char sayi_buf[32];
        sutun_yaz(ayar->id, 8);
        sutun_yaz(tur_etiketi(ayar), 14);

        snprintf(sayi_buf, sizeof(sayi_buf), "%ld", m->uretilen);
        sutun_yaz(sayi_buf, 10);

        snprintf(sayi_buf, sizeof(sayi_buf), "%ld", m->tuketilen);
        sutun_yaz(sayi_buf, 11);

        snprintf(sayi_buf, sizeof(sayi_buf), "%.3f", ort_bekleme);
        sutun_yaz(sayi_buf, 14);

        snprintf(sayi_buf, sizeof(sayi_buf), "%.2f", m->toplam_bloke_ms);
        sutun_yaz(sayi_buf, 12);

        printf("%.2f%%\n", bloke_orani);

        top_uretilen += m->uretilen;
        top_tuketilen += m->tuketilen;
        top_bekleme_ms += m->toplam_bekleme_ms;
        top_bekleme_sayisi += m->bekleme_sayisi;
        top_bloke_ms += m->toplam_bloke_ms;

        // üretici ve tüketici kilit bekleme ortalamasını ayrı görmek için sayaçları ayırıyoruz
        if (ayar->tur == TUR_URETICI) {
            uretici_bekleme_ms += m->toplam_bekleme_ms;
            uretici_bekleme_sayisi += m->bekleme_sayisi;
        } else {
            tuketici_bekleme_ms += m->toplam_bekleme_ms;
            tuketici_bekleme_sayisi += m->bekleme_sayisi;
        }
    }

    // bütün threadler kapandığı için tamponlarda kalan sayıları doğrudan topluyoruz
    for (int i = 0; i < g_ayarlar.tampon_sayisi; i++)
        tamponda_kalan += g_tamponlar[i].adet;

    double verim = (double)top_tuketilen / sure_sn;
    double uretim_hizi = (double)top_uretilen / sure_sn;
    double genel_ort_bekleme = top_bekleme_sayisi > 0
                                   ? top_bekleme_ms / (double)top_bekleme_sayisi
                                   : 0.0;
    double uretici_ort_bekleme = uretici_bekleme_sayisi > 0
                                     ? uretici_bekleme_ms / (double)uretici_bekleme_sayisi
                                     : 0.0;
    double tuketici_ort_bekleme = tuketici_bekleme_sayisi > 0
                                      ? tuketici_bekleme_ms / (double)tuketici_bekleme_sayisi
                                      : 0.0;
    double ort_bloke_ms = top_bloke_ms / (double)aktif_thread_sayisi;
    double ort_bloke_orani = (ort_bloke_ms / sure_ms) * 100.0;
    if (ort_bloke_orani > 100.0)
        ort_bloke_orani = 100.0;

    double kilitlenme_dk = ((double)kilitlenme_sayisi / sure_sn) * 60.0;
    double cpu_yuzde = (cpu_suresi_sn(&baslangic_rusage, &bitis_rusage) / sure_sn) * 100.0;

    // veri kaybı yoksa üretilen eksi tüketilen tamponlarda kalana eşit olmalı
    int tutarli = (top_uretilen - top_tuketilen) == tamponda_kalan;

    printf("\nGenel Performans Özeti\n\n");
    printf("Çalışma süresi         : %.2f sn\n", sure_sn);
    printf("Toplam üretilen        : %ld öğe, %.2f öğe/sn\n", top_uretilen, uretim_hizi);
    printf("Toplam tüketilen       : %ld öğe, verim %.2f öğe/sn\n", top_tuketilen, verim);
    printf("Tamponlarda kalan      : %ld öğe\n", tamponda_kalan);
    printf("Ortalama bekleme       : genel %.3f ms, üretici %.3f ms, tüketici %.3f ms\n",
           genel_ort_bekleme, uretici_ort_bekleme, tuketici_ort_bekleme);
    printf("Ortalama bloke süresi  : %.2f ms, %%%.2f\n", ort_bloke_ms, ort_bloke_orani);
    printf("Kilitlenme sıklığı     : %d adet, %.2f adet/dk\n", kilitlenme_sayisi, kilitlenme_dk);
    printf("CPU kullanımı          : %%%.2f\n", cpu_yuzde);
    printf("Tutarlılık denetimi    : %ld - %ld = %ld, tamponlarda %ld -> %s\n\n",
           top_uretilen, top_tuketilen, top_uretilen - top_tuketilen,
           tamponda_kalan, tutarli ? "TUTARLI" : "HATA");

    // rapor tabloları ve grafikler için tek satırlık CSV çıktısını yazıyoruz
    printf("CSV;%s;%.2f;%ld;%ld;%.2f;%.3f;%.2f;%.2f;%d;%.2f;%.2f\n",
           dosya_adi,
           sure_sn,
           top_uretilen,
           top_tuketilen,
           verim,
           genel_ort_bekleme,
           ort_bloke_ms,
           ort_bloke_orani,
           kilitlenme_sayisi,
           kilitlenme_dk,
           cpu_yuzde);
    fflush(stdout);

    pthread_mutex_destroy(&metrik_kilidi);
    metrik_acik = 0;
}