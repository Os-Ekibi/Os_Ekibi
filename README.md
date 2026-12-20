# Os_Ekibi

İşletim Sistemleri dersi dönem projesi.

Programda üretici ve tüketici thread'leri sınırlı boyutlu tamponlar üzerinden çalışıyor. Üreticiler belli aralıklarla sayı üretip tampona koyuyor, tüketiciler de bu sayıları alıp işliyor. Tampon doluysa üretici, boşsa tüketici bekliyor. Tamponlara erişimi mutex ve koşul değişkenleriyle koruduk. Bunun yanında bir izleyici thread kilitlenmeleri takip edip ekrana yazıyor, program bitince de verim, bekleme süreleri gibi ölçümler yazdırılıyor.

Hangi tamponların olacağı, hangi thread'in hangi tampona üretip hangisinden tüketeceği ve programın kaç saniye çalışacağı bir config dosyasından okunuyor.

## Grup ve görev dağılımı

Çalışma 10 Aralık'ta başladı, 20 Aralık'ta bitti.

- B241210074 1-A İlhan DALÇEK: config okuyucusu, üretici ve tüketici thread'leri, main, yardımcı fonksiyonlar, Makefile, deney 1 ve 2
- B241210058 1-A Mehmet Efe ÖZSABAN: tampon, senkronizasyon, log ve ölçümler, deney 4
- B241210016 1-A Kerem EROL: kilitlenme tespiti ve kilitlenme senaryosu, deney 3 ve 5

Raporda herkes kendi kısmını yazdı, kapak ve birleştirme İlhan'da.

## Derleme

Linux'ta gcc ve make ile derleniyor. Ubuntu'da gereken paketleri kurmak için:

```
sudo apt install build-essential
```

Proje klasöründe:

```
make          # programı derler, bin/simulasyon oluşur
make clean    # derlerken oluşan dosyaları siler
```

## Çalıştırma

```
./bin/simulasyon docs/deneyler/ornek.cfg
./bin/simulasyon docs/deneyler/deney1.cfg logs/deney1.log
```

Sadece config dosyası verirseniz üretme, tüketme, kilit alma, bırakma gibi bütün olaylar ekrana yazılıyor. Yanına bir de log dosyası verirseniz olaylar o dosyaya gidiyor, ekranda sadece kilitlenme uyarıları, 5 saniyede bir durum satırı ve en sondaki özet çıkıyor. Ctrl+C ile durdurulursa da özeti yazıp kapanıyor.

Ödevdeki beş deney için iki komut var:

```
make hizli_test    # her deneyi 10 saniye çalıştırır, denemek için
make deneyler      # her deneyi 3 kere 60 saniye çalıştırır, çıktılar docs/deneyler/ciktilar klasörüne yazılır
```

Bizim aldığımız çıktılar docs/deneyler/ciktilar klasöründe duruyor, deneyleri tekrar çalıştırmadan da bakılabilir. Teknik rapor docs/REPORT.pdf dosyasında. Log dosyaları çok büyük olduğu için repoya koymadık, deney 3'ün logundan kilitlenme, kurtarma, bloke ve çekişme satırlarını gösteren bir kesit deney3_1_log_kesiti.txt dosyasında.

Windows'ta WSL ile deniyorsanız projeyi /mnt/c altındaki bir klasörde değil, WSL'in kendi diskinde, mesela ev klasöründe çalıştırın. Log dosyası Windows diskine yazılınca her satır yavaş yazılıyor ve ölçümler olduğundan düşük çıkıyor. Biz de deneyleri bu yüzden WSL'in kendi diskinde çalıştırdık.

## Config dosyası

```
A[22]     A tamponu, kapasitesi 22
t:20      program 20 saniye çalışır
P1>A      P1 üreticisi A ya üretir
A>C1      C1 tüketicisi A dan tüketir
B>C3>A    C3 B den alıp A ya ekler
A+B>C1    C1 önce A sonra B kilidini alır, deney 3 teki kilitlenme için
P1:2      P1 her 2 ms de bir çalışır
// yorum
```

Satırların sırası fark etmiyor, boşluklara ve yorumlara bakılmıyor. Thread adları P ya da C ile başlayıp 1 ile 999 arası bir numarayla devam ediyor. En az 3 thread olmalı ve her thread'in hem bağlantısı hem periyodu yazılmalı. Yanlış bir satır varsa program kaçıncı satırda ne hatası olduğunu yazıp kapanıyor.

## Klasörler

```
src/                     kaynak kodlar
src/common/              ortak yardımcı fonksiyonlar
docs/REPORT.pdf          teknik rapor
docs/deneyler/           örnek config ve deney dosyaları
docs/deneyler/ciktilar/  make deneyler ile aldığımız çıktılar
```
