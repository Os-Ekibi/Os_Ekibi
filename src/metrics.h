/*
 * metrics.h
 * Performans ölçümlerini toplayan ve program sonu raporlarını basan modül.
 *
 * Çalışma boyunca her threadin üretim ve tüketim sayıları burada tutuluyor.
 * Kilit bekleme süreleri ile dolu veya boş tamponda bloke kalma süreleri de kaydediliyor.
 * Program çalışırken 5 saniyede bir kısa bir durum satırı ekrana basılıyor.
 * Süre bitince thread tablosu ile genel özet ve CSV satırı yazdırılıyor.
 *
 * B241210058 1-A Mehmet Efe ÖZSABAN
 */
#ifndef METRICS_H
#define METRICS_H

// Metrik dizisini sıfırlar ve koruma kilidini başlatır.
// CPU kullanımı hesabı için başlangıç ölçümünü alır.
void metrik_baslat(int thread_sayisi);

// Verilen threadin tampona eklediği sayı adedini bir artırır.
// Zincirli tüketicilerin çıkış tamponuna yaptığı eklemeler de burada sayılır.
void metrik_uretildi(int thread_no);

// Verilen threadin tampondan çıkardığı sayı adedini bir artırır.
void metrik_tuketildi(int thread_no);

// Threadin kilidi istediği an ile aldığı an arasındaki süreyi ms olarak kaydeder.
// Program sonunda üretici tüketici ve genel bekleme ortalamaları buradan hesaplanır.
void metrik_bekleme(int thread_no, double ms);

// Dolu veya boş tampon yüzünden koşul değişkeninde beklenen süreyi toplama ekler.
void metrik_bloke(int thread_no, double ms);

// Ana thread tarafından 5 saniyede bir çağrılır.
// Toplam üretim ile tüketimi ve tampon doluluklarını tek satırda yazar.
void metrik_durum_yaz(void);

// Bütün threadler bittikten sonra bir kez çağrılır.
// Thread tablosunu genel özeti tutarlılık denetimini ve CSV satırını ekrana basar.
void metrik_rapor(double calisma_suresi_sn, int kilitlenme_sayisi);

#endif