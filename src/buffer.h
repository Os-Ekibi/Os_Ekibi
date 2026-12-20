/*
 * buffer.h
 * Paylaşılan sınırlı tampon yapısı ve dairesel kuyruk fonksiyonları.
 *
 * Üretici ve tüketici threadler veriyi birbirine doğrudan aktarmıyor.
 * Arada paylaşılan bu tamponlar duruyor.
 * Baştan eleman çıkarınca kalan verileri kaydırmamak için dairesel kuyruk kullanıyoruz.
 * Her tampon kendi kilidine ve iki koşul değişkenine sahip.
 * Bu sayede A tamponu kilitliyken B tamponu çalışmaya devam edebiliyor.
 *
 * B241210058 1-A Mehmet Efe ÖZSABAN
 */
#ifndef BUFFER_H
#define BUFFER_H

#include <pthread.h>

// Bir tamponun verilerini ve kilit araçlarını tek yapıda topluyoruz.
// main.c bu yapıdan dizi açtığı için tam tanımı burada yer alıyor.
typedef struct {
    char ad;                     // tamponun harfi
    int kaynak_no;               // yapılandırmadaki tampon sırası
    int kapasite;                // tampona aynı anda sığacak en fazla sayı adedi
    int *veri;                   // sayıların tutulduğu dinamik dairesel dizi
    int bas;                     // sıradaki çıkarılacak sayının dizideki yeri
    int son;                     // sıradaki eklenecek sayının dizideki yeri
    int adet;                    // tamponda o an bulunan sayı adedi
    pthread_mutex_t kilit;       // aynı anda tek thread erişsin diye kullanılan mutex
    pthread_cond_t dolu_degil;   // tampon dolunca üreticilerin yer beklediği koşul
    pthread_cond_t bos_degil;    // tampon boşalınca tüketicilerin veri beklediği koşul
} Tampon;

// Tamponun veri dizisi için bellek ayırır ve başlangıç değerlerini sıfırlar.
// Mutex ile iki koşul değişkenini kullanıma hazır hale getirir.
// Her şey sorunsuz açılırsa 0 döner.
// Bellek veya pthread tarafında hata çıkarsa -1 döner.
int tampon_olustur(Tampon *t, char ad, int kapasite, int kaynak_no);

// Program kapanırken ayrılan diziyi geri verir ve kilit araçlarını siler.
// Tüm threadler kapandıktan sonra çağrılması gerekiyor.
void tampon_yok_et(Tampon *t);

// Tamponda yeni eleman koyacak yer kalmadıysa 1 döner.
// Boş yer varsa 0 döner ve sadece tampon kilidi tutulurken çağrılır.
int tampon_dolu_mu(const Tampon *t);

// Tamponda hiç eleman yoksa 1 döner.
// En az bir eleman varsa 0 döner ve yine kilit bizdeyken çağrılır.
int tampon_bos_mu(const Tampon *t);

// Dairesel kuyruğun sonuna yeni bir sayı ekler ve adet sayacını bir artırır.
// Kilit alma ve yer bekleme işi sync.c tarafında yapılıyor.
void tampon_ekle(Tampon *t, int deger);

// Dairesel kuyruğun başındaki sayıyı çıkarıp döner ve adet sayacını azaltır.
// Kilit alma ve veri bekleme işi yine sync.c tarafında yapılıyor.
int tampon_cikar(Tampon *t);

#endif