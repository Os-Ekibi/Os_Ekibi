/*
 * deadlock.h
 * Kilitlenme tespiti ve kurtarma. sync.c hangi thread'in hangi kilidi
 * beklediğini, aldığını ve bıraktığını buradaki fonksiyonlarla bildiriyor.
 * İzleyici thread bunlardan bekleme grafiğini çıkarıp kilitlenme, bloke
 * thread ve kaynak çekişmesi var mı diye bakıyor.
 *
 * thread_no thread'in, kaynak_no tamponun yapılandırmadaki sırası, ikisi de
 * 0'dan başlıyor. Kaynak dediğimiz şey tamponun kilidi.
 *
 * B241210016 1-A Kerem EROL
 */
#ifndef DEADLOCK_H
#define DEADLOCK_H

// Bir thread'in neyi beklediği
typedef enum {
    BEKLEME_KILIT = 0,   // tamponun kilidi başka thread'de
    BEKLEME_YER,         // tampon dolu, yer açılmasını bekliyor
    BEKLEME_VERI         // tampon boş, veri gelmesini bekliyor
} BeklemeTuru;

// Tabloları sıfırlar. main thread'leri başlatmadan önce bir kere çağırıyor.
void dl_baslat(int thread_sayisi, int kaynak_sayisi);

// Thread beklemeye başlamadan hemen önce çağrılır. Kilit beklerken kilidi
// istemeden önce, yer ya da veri beklerken pthread_cond_wait'ten önce
// çağrılmalı. pthread_cond_wait kilidi bıraktığı için ondan önce dl_birakti da
// çağrılmalı, yoksa uyuyan thread kilidi hala tutuyor gibi görünür.
void dl_bekliyor(int thread_no, int kaynak_no, BeklemeTuru tur);

// Thread kilidi aldıktan hemen sonra çağrılır, bekleme kaydını da siler.
void dl_aldi(int thread_no, int kaynak_no);

// Thread kilidi bırakmadan hemen önce çağrılır.
void dl_birakti(int thread_no, int kaynak_no);

// Bekleme kaydını siler. Koşul beklemesinden uyanınca ya da kilidi almaktan
// vazgeçilince çağrılır.
void dl_bekleme_bitti(int thread_no);

// İzleyici thread'in fonksiyonu. Program kapanana kadar 100 ms'de bir
// tabloları kontrol ediyor. arg kullanılmıyor.
void *dl_izleyici_calis(void *arg);

// Thread kurban seçildiyse 1, seçilmediyse 0 döner. 1 sadece bir kere dönüyor,
// thread de bunu görünce beklediği kilitten vazgeçip elindekini bırakmalı.
int dl_kurban_mi(int thread_no);

// Şu ana kadar bulunan kilitlenme sayısı, döngüler ve tıkanmalar toplamı.
int dl_kilitlenme_sayisi(void);

// Programın sonunda kilitlenme özetini yazar ve tabloları temizler. Bütün
// thread'ler bittikten sonra ve log kapanmadan önce çağrılmalı.
void dl_kapat(void);

#endif
