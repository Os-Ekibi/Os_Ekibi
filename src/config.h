/*
 * config.h
 * Config dosyasını okuyan fonksiyonlar ve okuduğumuz bilgileri tuttuğumuz
 * structlar. Program hangi tamponlar olacak, hangi thread hangi tampona üretip
 * hangisinden tüketecek ve kaç saniye çalışacak bunları bu dosyadan
 * öğreniyor.
 *
 * Dosyaya yazılabilecek satırlar şunlar:
 *   A[22]   A tamponu, 22 sayı alıyor
 *   t:20    program 20 saniye çalışsın
 *   P1>A    P1 üreticisi A ya üretiyor
 *   A>C1    C1 tüketicisi A dan tüketiyor
 *   B>C3>A  C3 B den alıp A ya ekliyor, hem tüketici hem üretici gibi
 *   A+B>C1  C1 önce A sonra B kilidini alıyor, deney 3 teki kilitlenme için
 *   P1:2    P1 her 2 ms de bir çalışıyor
 *   //      bundan sonrası yorum
 *
 * Thread adları P ya da C ile başlayıp 1 ile 999 arası bir sayıyla devam
 * ediyor, P1 ya da C12 gibi. P üretici, C tüketici oluyor.
 *
 * B241210074 1-A İlhan DALÇEK
 */
#ifndef CONFIG_H
#define CONFIG_H

#define MAKS_TAMPON 26   // tampon adı A-Z arası tek harf olduğu için en fazla 26 tane
#define MAKS_THREAD 64   // en fazla kaç thread olabilir
#define MAKS_ID     16   // P1, C10 gibi adların en uzun hali, sondaki '\0' da dahil
#define YOK         -1   // thread'in kullanmadığı tampon alanlarına bunu yazıyoruz

// thread'in ne iş yaptığı
typedef enum {
    TUR_URETICI,       // P1>A
    TUR_TUKETICI,      // A>C1, zincirli B>C3>A da bu tür
    TUR_IKI_KILITLI    // A+B>C1
} ThreadTuru;

// bir tamponun adı ve kapasitesi
typedef struct {
    char ad;
    int kapasite;
} TamponAyar;

// Bir thread'in ayarları. giris, giris2 ve cikis da tampon harfi yok, tamponlar
// dizisindeki sırası var. Kullanılmayan alanlara YOK yazılıyor, mesela
// üreticinin girişi ya da normal tüketicinin çıkışı gibi.
typedef struct {
    char id[MAKS_ID];    // P1, C3 gibi
    ThreadTuru tur;
    int giris;           // tükettiği tampon, iki kilitlide ilk kilitlediği
    int giris2;          // iki kilitlinin ikinci kilitlediği tampon
    int cikis;           // ürettiği tampon
    int periyot_ms;      // üreticide üretim aralığı, tüketicide işlem süresi
} ThreadAyar;

// config dosyasından okunan her şey
typedef struct {
    TamponAyar tamponlar[MAKS_TAMPON];   // dosyadaki sırayla
    int tampon_sayisi;
    ThreadAyar threadler[MAKS_THREAD];   // dosyada ilk geçtikleri sırayla
    int thread_sayisi;
    int sure_sn;                         // kaç saniye çalışacak
} Ayarlar;

// Dosyayı okuyup ayarları dolduruyor, her şey düzgünse 0 dönüyor. Yanlış bir
// satır ya da eksik bir şey varsa hatayı satır numarasıyla stderr'e yazıp
// -1 dönüyor.
int ayarlari_oku(const char *dosya_yolu, Ayarlar *ayarlar);

// Okunan ayarları program başında görelim diye tablo gibi ekrana yazıyor.
void ayarlari_yazdir(const Ayarlar *ayarlar);

// Tampon harfinin tamponlar dizisindeki sırasını veriyor. Böyle bir tampon
// yoksa YOK dönüyor.
int tampon_indeksi(const Ayarlar *ayarlar, char ad);

#endif
