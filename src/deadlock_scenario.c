/*
 * deadlock_scenario.c
 * Deney 3'teki iki kilitli tüketici thread.
 *
 * A+B>C1 diye yazılan tüketici önce A'nın, sonra B'nin kilidini alıyor. B+A>C2
 * ise aynı kilitleri ters sırada alıyor. C1 A'yı, C2 de B'yi tutarken ikisi
 * birbirinin kilidini isterse ikisi de devam edemiyor, yani kilitlenme oluyor.
 * İzleyici thread bunu fark edip ikisinden birini kurban seçiyor.
 *
 * Kurban seçilen thread'de kilit_al -1 dönüyor. Thread elindeki ilk kilidi
 * bırakıyor, rastgele bir süre bekleyip baştan başlıyor. Böylece diğer thread
 * beklediği kilidi alıp devam edebiliyor.
 *
 * Bu thread iki kilidi kendisi tuttuğu için guvenli_cikar'ı kullanamıyor,
 * tampondan direkt tampon_cikar ile alıyor. guvenli_cikar'ın yaptığı işleri,
 * yani "tüketti" logunu, metriği ve bekleyen üreticiyi uyandırmayı da kendisi
 * yapıyor.
 *
 * B241210016 1-A Kerem EROL
 */
#include "deadlock_scenario.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>

#include "common/utils.h"
#include "logger.h"
#include "metrics.h"
#include "sistem.h"
#include "sync.h"

#define KILIT_ARASI         1     // iki kilit arasında beklenen süre, ms
#define GERI_CEKILME_EN_AZ  50    // kurban olunca en az bu kadar bekliyor, ms
#define GERI_CEKILME_EN_COK 100   // kurban olunca en fazla bu kadar bekliyor, ms

// Tampondan bir sayı alır, loga ve metriklere yazar. Tamponun kilidi bizdeyken
// ve tampon boş değilken çağrılmalı.
static void birini_tuket(const ThreadBaglam *b, Tampon *t)
{
    int deger = tampon_cikar(t);

    metrik_tuketildi(b->no);
    log_yaz(b->ayar->id, "tüketti: %d <- %c (%d/%d)", deger, t->ad, t->adet, t->kapasite);

    // Tamponda bir yer açıldı, dolu diye bekleyen üretici varsa onu uyandırıyoruz.
    // Haber vermezsek tampon boşalsa bile uyumaya devam eder.
    if (pthread_cond_signal(&t->dolu_degil) != 0)
        hata_cik("bekleyen üretici uyandırılamadı");
}

void *iki_kilitli_calis(void *arg)
{
    ThreadBaglam *b = arg;
    const ThreadAyar *ayar = b->ayar;
    Tampon *ilk = &g_tamponlar[ayar->giris];
    Tampon *ikinci = &g_tamponlar[ayar->giris2];
    int alinan = 0;           // iki tampondan toplam kaç sayı aldı
    int geri_cekilme = 0;     // kaç kere kurban oldu

    // rand bütün thread'lerde ortak bir değişken kullanıyor. rand_r ise bizim
    // verdiğimiz değişkeni kullandığı için thread'ler birbirini etkilemiyor.
    unsigned int tohum = b->no + 1;

    log_yaz(ayar->id, "başladı, önce %c sonra %c kilidini alacak, periyot %d ms",
            g_ayarlar.tamponlar[ayar->giris].ad, g_ayarlar.tamponlar[ayar->giris2].ad,
            ayar->periyot_ms);

    while (atomic_load(&g_calisiyor)) {
        // Elinde kilit olmayan thread döngüye giremez, kurban da seçilemez.
        // Burada -1 dönerse ya program kapanıyordur ya da kilit hiç
        // alınamamıştır, ikisinde de thread'i bitiriyoruz.
        if (kilit_al(ilk, b->no) != 0)
            break;

        // İlk kilidi tutarken biraz bekliyoruz ki ters sırada çalışan thread de
        // kendi ilk kilidini alabilsin. Bu bekleme olmazsa kilitlenme çok az olur.
        uyu_ms(KILIT_ARASI);

        if (kilit_al(ikinci, b->no) != 0) {
            // ikinci kilitten vazgeçtik, döngü açılsın diye ilkini de bırakıyoruz
            kilit_birak(ilk, b->no);
            if (!atomic_load(&g_calisiyor))
                break;

            // Süreyi rastgele seçiyoruz, hep aynı olsa thread'ler aynı anda
            // başlayıp yine kilitlenirdi. İlk denemede en fazla 10 ms bekliyorduk,
            // kurban hemen dönüp yine kilitlendiği için üreticiler kilide
            // giremiyordu. 50-100 ms yapınca verim neredeyse iki katına çıktı.
            int bekleme = GERI_CEKILME_EN_AZ +
                          rand_r(&tohum) % (GERI_CEKILME_EN_COK - GERI_CEKILME_EN_AZ + 1);
            geri_cekilme++;
            log_yaz(ayar->id, "geri çekildi, %d ms sonra yeniden deneyecek", bekleme);
            uyu_ms(bekleme);
            continue;
        }

        // İki tamponda da veri varsa ikisinden birer sayı alıyoruz. Biri boşsa
        // burada beklemiyoruz, çünkü iki kilidi tutarak beklersek üreticiler
        // tampona hiç ekleyemez ve beklediğimiz veri hiç gelmez.
        if (!tampon_bos_mu(ilk) && !tampon_bos_mu(ikinci)) {
            birini_tuket(b, ilk);
            birini_tuket(b, ikinci);
            alinan += 2;
        }

        // kilitleri aldığımız sıranın tersiyle bırakıyoruz
        kilit_birak(ikinci, b->no);
        kilit_birak(ilk, b->no);

        uyu_ms(ayar->periyot_ms);   // işlem süresi, tampon boşsa tekrar deneme aralığı
    }

    log_yaz(ayar->id, "bitti, %d sayı tüketti, %d kez geri çekildi", alinan, geri_cekilme);
    return NULL;
}
