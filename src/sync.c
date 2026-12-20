/*
 * sync.c
 * Tampon kilitleme ve koşul değişkenleriyle güvenli ekleme çıkarma kodları.
 *
 * Kilit alırken normal lock çağrısı kullansak kapanışta threadler takılı kalabilirdi.
 * O yüzden 100 ms zaman aşımlı deneme yapıp her turda durumu kontrol ediyoruz.
 * İki kilitli deneyde kurban seçilen thread de bu sayede kilitten vazgeçebiliyor.
 *
 * B241210058 1-A Mehmet Efe ÖZSABAN
 */
#include "sync.h"

#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "common/utils.h"
#include "deadlock.h"
#include "logger.h"
#include "metrics.h"
#include "sistem.h"

#define KILIT_DENEME_MS          100L   // her timedlock denemesinin bekleme süresi
#define UYANDIRMA_ZAMAN_ASIMI_MS 500L   // kapanışta broadcast öncesi kilit bekleme sınırı

// pthread_mutex_timedlock şimdiki saatin üstüne eklenecek hedef zamanı istiyor.
// CLOCK_REALTIME değerine ek_ms milisaniye ekleyip timespec yapısını hazırlar.
static int zaman_asimi_hazirla(struct timespec *ts, long ek_ms)
{
    if (clock_gettime(CLOCK_REALTIME, ts) != 0)
        return -1;

    // saniye ve nanosaniye kısımlarını ayrı ekleyip nanosaniye taşmasını düzeltiyoruz
    ts->tv_sec += ek_ms / 1000L;
    ts->tv_nsec += (ek_ms % 1000L) * 1000000L;
    if (ts->tv_nsec >= 1000000000L) {
        ts->tv_sec += 1;
        ts->tv_nsec -= 1000000000L;
    }
    return 0;
}

// Verilen tamponun kilidini 100 ms aralıklarla deneyerek alır.
// Kilit alınırsa bekleme süresini metriğe yazar ve izleyiciye bildirir.
// Kapanış başladıysa veya thread kurban seçildiyse -1 döner.
int kilit_al(Tampon *t, int thread_no)
{
    if (!t || thread_no < 0 || thread_no >= g_ayarlar.thread_sayisi)
        return -1;

    const char *kimlik = g_ayarlar.threadler[thread_no].id;
    double baslangic = simdi_ms();

    // kilidi istemeden hemen önce izleyiciye bu kaynağı beklediğimizi bildiriyoruz
    dl_bekliyor(thread_no, t->kaynak_no, BEKLEME_KILIT);

    while (1) {
        // her deneme başında kapanış bayrağına ve kurban durumuna bakıyoruz
        if (!atomic_load(&g_calisiyor) || dl_kurban_mi(thread_no)) {
            dl_bekleme_bitti(thread_no);
            return -1;
        }

        struct timespec son_an;
        if (zaman_asimi_hazirla(&son_an, KILIT_DENEME_MS) != 0) {
            fprintf(stderr, "HATA: zaman aşımı hesaplanamadı\n");
            dl_bekleme_bitti(thread_no);
            return -1;
        }

        int rc = pthread_mutex_timedlock(&t->kilit, &son_an);
        if (rc == 0) {
            // kilit alındı ve dl_aldi çağrısı bekleme kaydını da temizliyor
            double gecen = simdi_ms() - baslangic;
            dl_aldi(thread_no, t->kaynak_no);
            metrik_bekleme(thread_no, gecen);
            log_yaz(kimlik, "%c kilidini aldı", t->ad);
            return 0;
        }

        // 100 ms dolduysa döngü başına dönüp kapanış ve kurban kontrolü yapıyoruz
        if (rc == ETIMEDOUT)
            continue;

        // zaman aşımı dışında gerçek bir mutex hatası çıktıysa bildirip çıkıyoruz
        fprintf(stderr, "HATA: %s için %c kilidi alınamadı: %s\n",
                kimlik, t->ad, strerror(rc));
        dl_bekleme_bitti(thread_no);
        return -1;
    }
}

// Tutulan tampon kilidini bırakıp izleyiciye ve loga haber verir.
// Başka thread kilidi hemen kapıp kaydı ezmesin diye dl_birakti önce çağrılır.
void kilit_birak(Tampon *t, int thread_no)
{
    if (!t || thread_no < 0 || thread_no >= g_ayarlar.thread_sayisi)
        return;

    const char *kimlik = g_ayarlar.threadler[thread_no].id;

    // kilit hala bizdeyken sahiplik kaydını temizliyoruz
    dl_birakti(thread_no, t->kaynak_no);
    log_yaz(kimlik, "%c kilidini bıraktı", t->ad);

    int rc = pthread_mutex_unlock(&t->kilit);
    if (rc != 0)
        fprintf(stderr, "HATA: %s için %c kilidi bırakılamadı: %s\n",
                kimlik, t->ad, strerror(rc));
}

// Tampon doluysa yer açılana kadar bekler ve sonra yeni sayıyı ekler.
// Ekleme bitince üretim sayacını artırıp veri bekleyen bir tüketiciyi uyandırır.
// İşlem başarılıysa 0 döner.
// Kapanış veya hata durumunda -1 döner.
int guvenli_ekle(Tampon *t, int deger, int thread_no)
{
    if (!t || thread_no < 0 || thread_no >= g_ayarlar.thread_sayisi)
        return -1;

    if (kilit_al(t, thread_no) != 0)
        return -1;

    const char *kimlik = g_ayarlar.threadler[thread_no].id;

    // koşul değişkeni sebepsiz uyanabildiği için if yerine while kullanıyoruz
    while (tampon_dolu_mu(t) && atomic_load(&g_calisiyor)) {
        double bekle_bas = simdi_ms();

        log_yaz(kimlik, "%c dolu, bekliyor", t->ad);

        // cond_wait uyurken kilidi geçici bıraktığı için önce izleyiciye haber veriyoruz
        dl_birakti(thread_no, t->kaynak_no);
        dl_bekliyor(thread_no, t->kaynak_no, BEKLEME_YER);

        int rc = pthread_cond_wait(&t->dolu_degil, &t->kilit);

        // uyanınca kilit tekrar bizde olduğu için beklemeyi bitirip sahipliği yazıyoruz
        dl_bekleme_bitti(thread_no);
        dl_aldi(thread_no, t->kaynak_no);
        metrik_bloke(thread_no, simdi_ms() - bekle_bas);

        if (rc != 0) {
            fprintf(stderr, "HATA: %s dolu_degil beklemesinde sorun: %s\n",
                    kimlik, strerror(rc));
            kilit_birak(t, thread_no);
            return -1;
        }
    }

    // kapanış sinyaliyle uyandıysak sayı eklemeden kilidi bırakıp çıkıyoruz
    if (!atomic_load(&g_calisiyor)) {
        kilit_birak(t, thread_no);
        return -1;
    }

    // sayıyı ekleyip sayacı ve logu kilit altındayken güncelliyoruz
    tampon_ekle(t, deger);
    metrik_uretildi(thread_no);
    log_yaz(kimlik, "üretti: %d -> %c (%d/%d)", deger, t->ad, t->adet, t->kapasite);

    // yeni veri geldiği için boş tamponda bekleyen bir tüketiciyi uyandırıyoruz
    int rc = pthread_cond_signal(&t->bos_degil);
    if (rc != 0)
        fprintf(stderr, "UYARI: %c bos_degil sinyali gönderilemedi: %s\n",
                t->ad, strerror(rc));

    kilit_birak(t, thread_no);
    return 0;
}

// Tampon boşsa veri gelene kadar bekler ve sonra bir sayı çıkarır.
// Çıkarılan sayıyı deger adresine yazıp yer bekleyen bir üreticiyi uyandırır.
// İşlem başarılıysa 0 döner.
// Kapanış veya hata durumunda -1 döner.
int guvenli_cikar(Tampon *t, int *deger, int thread_no)
{
    if (!t || !deger || thread_no < 0 || thread_no >= g_ayarlar.thread_sayisi)
        return -1;

    if (kilit_al(t, thread_no) != 0)
        return -1;

    const char *kimlik = g_ayarlar.threadler[thread_no].id;

    // sebepsiz uyanma ihtimaline karşı boş kontrolünü yine while ile yapıyoruz
    while (tampon_bos_mu(t) && atomic_load(&g_calisiyor)) {
        double bekle_bas = simdi_ms();

        log_yaz(kimlik, "%c boş, bekliyor", t->ad);

        // koşul beklemesine girerken kilit geçici bırakıldığı için izleyiciyi güncelliyoruz
        dl_birakti(thread_no, t->kaynak_no);
        dl_bekliyor(thread_no, t->kaynak_no, BEKLEME_VERI);

        int rc = pthread_cond_wait(&t->bos_degil, &t->kilit);

        // uyanınca kilit geri alındığı için beklemeyi bitirip sahipliği kaydediyoruz
        dl_bekleme_bitti(thread_no);
        dl_aldi(thread_no, t->kaynak_no);
        metrik_bloke(thread_no, simdi_ms() - bekle_bas);

        if (rc != 0) {
            fprintf(stderr, "HATA: %s bos_degil beklemesinde sorun: %s\n",
                    kimlik, strerror(rc));
            kilit_birak(t, thread_no);
            return -1;
        }
    }

    // kapanış için uyandırıldıysak çıkarma yapmadan çıkıyoruz
    if (!atomic_load(&g_calisiyor)) {
        kilit_birak(t, thread_no);
        return -1;
    }

    // tampondan sayıyı alıp sayacı ve doluluk logunu kilit altındayken yazıyoruz
    int cikan = tampon_cikar(t);
    *deger = cikan;
    metrik_tuketildi(thread_no);
    log_yaz(kimlik, "tüketti: %d <- %c (%d/%d)", cikan, t->ad, t->adet, t->kapasite);

    // yer açıldığı için dolu tamponda bekleyen bir üreticiyi uyandırıyoruz
    int rc = pthread_cond_signal(&t->dolu_degil);
    if (rc != 0)
        fprintf(stderr, "UYARI: %c dolu_degil sinyali gönderilemedi: %s\n",
                t->ad, strerror(rc));

    kilit_birak(t, thread_no);
    return 0;
}

// Kapanışta g_calisiyor sıfır yapıldıktan sonra ana thread tarafından çağrılır.
// Sinyal kaçmaması için kilidi kısa süre almaya çalışıp broadcast gönderir.
// O an kilitlenme varsa ana thread takılmasın diye 500 ms zaman aşımı koyduk.
void tum_bekleyenleri_uyandir(void)
{
    for (int i = 0; i < g_ayarlar.tampon_sayisi; i++) {
        Tampon *t = &g_tamponlar[i];
        struct timespec son_an;
        int kilit_alindi = 0;

        if (zaman_asimi_hazirla(&son_an, UYANDIRMA_ZAMAN_ASIMI_MS) == 0 &&
            pthread_mutex_timedlock(&t->kilit, &son_an) == 0) {
            kilit_alindi = 1;
        }

        // hem üreticileri hem tüketicileri aynı anda uyandırıyoruz
        pthread_cond_broadcast(&t->dolu_degil);
        pthread_cond_broadcast(&t->bos_degil);

        if (kilit_alindi)
            pthread_mutex_unlock(&t->kilit);
    }
}