/*
 * buffer.c
 * Sınırlı tampon veri yapısının bellek yönetimi ve dairesel kuyruk işlemleri.
 *
 * Tampon dizisini dairesel kuyruk mantığıyla kullanıyoruz.
 * Son indeksi dizinin ucuna gelince mod işlemiyle tekrar başa sarıyor.
 * Bu yöntem sayesinde baştan eleman çıkarınca diğer sayıları kaydırmıyoruz.
 * Kilit alma ve bekleme işleri bu dosyada değil sync.c içinde yapılıyor.
 *
 * B241210058 1-A Mehmet Efe ÖZSABAN
 */
#include "buffer.h"

#include <stdio.h>
#include <stdlib.h>

// Tamponun veri dizisini dinamik olarak ayırır ve başlangıç alanlarını sıfırlar.
// Adımlardan biri hata verirse açılan bellek ve kilitleri geri verip -1 döner.
int tampon_olustur(Tampon *t, char ad, int kapasite, int kaynak_no)
{
    // geçersiz işaretçi veya sıfırın altında kapasite gelirse tampon açılmaz
    if (!t || kapasite <= 0) {
        fprintf(stderr, "HATA: geçersiz tampon ayarları, kapasite %d\n", kapasite);
        return -1;
    }

    // kapasite kadar int dizisi ayırıyoruz
    t->veri = malloc((size_t)kapasite * sizeof(int));
    if (!t->veri) {
        fprintf(stderr, "HATA: %c tamponu için bellek ayrılamadı\n", ad);
        return -1;
    }

    // aynı anda tek thread erişsin diye mutexi başlatıyoruz
    if (pthread_mutex_init(&t->kilit, NULL) != 0) {
        fprintf(stderr, "HATA: %c tamponunun kilidi başlatılamadı\n", ad);
        free(t->veri);
        t->veri = NULL;
        return -1;
    }

    // tampon dolunca üreticilerin bekleyeceği koşul değişkenini açıyoruz
    if (pthread_cond_init(&t->dolu_degil, NULL) != 0) {
        fprintf(stderr, "HATA: %c tamponunun dolu_degil koşulu başlatılamadı\n", ad);
        pthread_mutex_destroy(&t->kilit);
        free(t->veri);
        t->veri = NULL;
        return -1;
    }

    // tampon boşalınca tüketicilerin bekleyeceği koşul değişkenini açıyoruz
    if (pthread_cond_init(&t->bos_degil, NULL) != 0) {
        fprintf(stderr, "HATA: %c tamponunun bos_degil koşulu başlatılamadı\n", ad);
        pthread_cond_destroy(&t->dolu_degil);
        pthread_mutex_destroy(&t->kilit);
        free(t->veri);
        t->veri = NULL;
        return -1;
    }

    // tüm kaynaklar sorunsuz açıldığı için tampon alanlarını dolduruyoruz
    t->ad = ad;
    t->kaynak_no = kaynak_no;
    t->kapasite = kapasite;
    t->bas = 0;
    t->son = 0;
    t->adet = 0;
    return 0;
}

// Program kapanırken tüm threadler bittikten sonra çağrılır.
// Koşul değişkenlerini mutexi ve ayrılan veri dizisini temizler.
void tampon_yok_et(Tampon *t)
{
    if (!t)
        return;

    // destroy çağrılarında hata çıkarsa ekrana uyarı yazdırıyoruz
    if (pthread_cond_destroy(&t->bos_degil) != 0)
        fprintf(stderr, "UYARI: %c tamponunun bos_degil koşulu silinemedi\n", t->ad);
    if (pthread_cond_destroy(&t->dolu_degil) != 0)
        fprintf(stderr, "UYARI: %c tamponunun dolu_degil koşulu silinemedi\n", t->ad);
    if (pthread_mutex_destroy(&t->kilit) != 0)
        fprintf(stderr, "UYARI: %c tamponunun kilidi silinemedi\n", t->ad);

    // veri dizisini geri verip tampon alanlarını sıfırlıyoruz
    free(t->veri);
    t->veri = NULL;
    t->kapasite = 0;
    t->bas = 0;
    t->son = 0;
    t->adet = 0;
}

// Tampondaki sayı adedi kapasiteye ulaştıysa 1 döner.
// Dışarıdaki kod kilidi tuttuğu için burada ayrıca kilit almıyoruz.
int tampon_dolu_mu(const Tampon *t)
{
    if (!t)
        return 1;
    return t->adet >= t->kapasite;
}

// Tamponda hiç eleman kalmadıysa 1 döner.
// Yine yalnızca tampon kilidi tutulurken çağrılır.
int tampon_bos_mu(const Tampon *t)
{
    if (!t)
        return 1;
    return t->adet <= 0;
}

// Dairesel kuyruğun sonuna yeni sayıyı yazar ve son indeksini ilerletir.
// Kilit dışarıda alındığı için burada bekleme yapmıyoruz.
void tampon_ekle(Tampon *t, int deger)
{
    if (!t || !t->veri || tampon_dolu_mu(t))
        return;

    // sayıyı sıradaki boş göze koyup son indeksini dairesel olarak ilerletiyoruz
    t->veri[t->son] = deger;
    t->son = (t->son + 1) % t->kapasite;
    t->adet++;
}

// Dairesel kuyruğun başındaki sayıyı çıkarıp döner.
// Tampon boş veya geçersiz ise -1 döner.
int tampon_cikar(Tampon *t)
{
    if (!t || !t->veri || tampon_bos_mu(t))
        return -1;

    // kuyruğun başındaki elemanı okuyup bas indeksini dairesel ilerletiyoruz
    int deger = t->veri[t->bas];
    t->bas = (t->bas + 1) % t->kapasite;
    t->adet--;
    return deger;
}