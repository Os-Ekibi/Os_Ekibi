/*
 * logger.h
 * Thread güvenli ve zaman damgalı loglama modülü.
 *
 * Aynı anda birçok thread log yazdığı için satırlar birbirine karışabiliyor.
 * Bunu engellemek için içeride tek bir mutex kullanıyoruz.
 * Dosya yolu NULL gelirse ayrıntılı mod açılıyor ve her olay ekrana basılıyor.
 * Dosya yolu verilirse özet moda geçiliyor ve detaylar dosyaya kaydediliyor.
 * Ekrana çok yazı basmak hızı düşürdüğü için deneylerde özet mod kullanılıyor.
 *
 * B241210058 1-A Mehmet Efe ÖZSABAN
 */
#ifndef LOGGER_H
#define LOGGER_H

// Log kilidini kurar ve dosya yolu verildiyse o dosyayı yazma modunda açar.
// Dosya yolu NULL ise ayrıntılı modda sadece ekrana yazacak şekilde hazırlanır.
// Sorunsuz açılırsa 0 döner.
// Dosya veya kilit açılamazsa -1 döner.
int log_baslat(const char *dosya_yolu);

// Üretim tüketim kilit alma ve bekleme gibi normal olay satırlarını yazar.
// Satırın başına geçen saniyeyi ve thread adını otomatik olarak ekler.
// Ayrıntılı modda ekrana yazılır.
// Özet modda ise sadece dosyaya kaydedilir.
void log_yaz(const char *kimlik, const char *bicim, ...);

// Kilitlenme alarmları ve 5 saniyelik durum özetleri gibi önemli satırları yazar.
// Her iki modda da ekranda görünür.
// Özet modda dosya açıksa aynı satır dosyaya da kaydedilir.
void log_onemli(const char *kimlik, const char *bicim, ...);

// Programın en sonunda açık log dosyasını kapatır ve log kilidini temizler.
void log_kapat(void);

#endif