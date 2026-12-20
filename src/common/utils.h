/*
 * utils.h
 * Her yerde kullandığımız küçük yardımcı fonksiyonlar. Zaman ölçmek, thread'i
 * biraz uyutmak ve artık devam edemeyeceğimiz bir hata olunca programı
 * kapatmak için.
 *
 * B241210074 1-A İlhan DALÇEK
 */
#ifndef UTILS_H
#define UTILS_H

// Programın başladığı anı kaydediyor. Bütün süreleri bu ana göre ölçtüğümüz
// için main'de thread'lerden önce bir kere çağırmak lazım.
void zaman_baslat(void);

// zaman_baslat'tan beri kaç milisaniye geçtiğini veriyor. Log satırlarındaki
// zaman ve bekleme süreleri hep bununla ölçülüyor.
double simdi_ms(void);

// Thread'i verilen ms kadar uyutuyor. Üreticinin üretim aralığı ve tüketicinin
// işlem süresi bununla bekleniyor.
void uyu_ms(int ms);

// Hatayı stderr'e yazıp programı 1 ile kapatıyor. Devam etmenin bi anlamı
// olmayan yerlerde kullanıyoruz, mesela saat okunamazsa.
void hata_cik(const char *mesaj);

#endif
