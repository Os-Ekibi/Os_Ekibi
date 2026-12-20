/*
 * sync.h
 * Tamponlara güvenli erişim sağlayan senkronizasyon katmanı.
 *
 * Üretici ve tüketici threadler ham tampon fonksiyonlarını doğrudan çağırmıyor.
 * Bütün tampon erişimleri bu dosyadaki fonksiyonlar üzerinden geçiyor.
 * Kilit alırken sonsuza kadar takılmamak için 100 ms zaman aşımlı deneme yapıyoruz.
 * Kapanış anında veya kurban seçiminde threadler kilitten vazgeçip çıkabiliyor.
 *
 * B241210058 1-A Mehmet Efe ÖZSABAN
 */
#ifndef SYNC_H
#define SYNC_H

#include "buffer.h"

// Verilen tamponun kilidini thread_no numaralı thread için 100 ms aralıklarla dener.
// Her turda kapanış bayrağına ve kurban durumuna bakar.
// Kilit alınırsa metriklere ve loga yazıp 0 döner.
// Kapanış veya kurban nedeniyle vazgeçilirse -1 döner.
int kilit_al(Tampon *t, int thread_no);

// Daha önce alınan tampon kilidini bırakır.
// Kilitlenme modülündeki sahiplik kaydını temizler ve olayı loga yazar.
void kilit_birak(Tampon *t, int thread_no);

// Tampona güvenli biçimde yeni bir sayı ekler.
// Tampon doluysa yer açılana kadar koşul değişkeninde bekler ve bloke süresini kaydeder.
// Ekleme yapınca üretim sayacını artırıp bekleyen bir tüketiciyi uyandırır.
// İşlem başarılıysa 0 döner.
// Kapanış yüzünden çıkıldıysa -1 döner.
int guvenli_ekle(Tampon *t, int deger, int thread_no);

// Tampondan güvenli biçimde bir sayı çıkarıp deger adresine yazar.
// Tampon boşsa yeni veri gelene kadar koşul değişkeninde bekler.
// Çıkarma yapınca tüketim sayacını artırıp bekleyen bir üreticiyi uyandırır.
// İşlem başarılıysa 0 döner.
// Kapanış yüzünden çıkıldıysa -1 döner.
int guvenli_cikar(Tampon *t, int *deger, int thread_no);

// Program kapanırken ana thread tarafından bir kez çağrılır.
// Tüm tamponların koşul değişkenlerine broadcast gönderip bekleyen threadleri uyandırır.
void tum_bekleyenleri_uyandir(void);

#endif