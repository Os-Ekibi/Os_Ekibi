/*
 * producer.c
 * Üretici thread'in yaptığı iş.
 *
 * Her üretici config dosyasındaki periyodu kadar bekliyor, bir sayı üretiyor
 * ve hedef tampona ekliyor. Ürettiği sayının başında kendi numarası var, mesela
 * P2'nin 5. sayısı 200005 oluyor. Bunu logda hangi sayının hangi üreticiden
 * geldiğini ve zincirli tüketicilerden geçerken nasıl değiştiğini görebilmek
 * için yaptık.
 *
 * Eklemeyi guvenli_ekle ile yapıyoruz, tampon doluysa yer açılana kadar orda
 * bekliyor ve o sırada başka thread tampona dokunamıyor. "üretti" log
 * satırını da guvenli_ekle yazıyor çünkü tamponun o anki doluluğunu kilit
 * ondayken o biliyor.
 *
 * B241210074 1-A İlhan DALÇEK
 */
#include "producer.h"

#include <stdatomic.h>
#include <stdlib.h>

#include "common/utils.h"
#include "logger.h"
#include "sistem.h"
#include "sync.h"

void *uretici_calis(void *arg)
{
    ThreadBaglam *b = arg;
    const ThreadAyar *ayar = b->ayar;
    Tampon *hedef = &g_tamponlar[ayar->cikis];

    // P2 deki 2 yi alıyoruz, 1 ile 999 arasında olduğuna config okurken
    // zaten bakılıyor
    int numara = atoi(ayar->id + 1);
    int sayac = 0;   // bu thread'in tampona eklediği sayı adedi, en sonda loga yazıyoruz

    log_yaz(ayar->id, "başladı, %c tamponuna her %d ms'de üretecek",
            g_ayarlar.tamponlar[ayar->cikis].ad, ayar->periyot_ms);

    while (atomic_load(&g_calisiyor)) {
        uyu_ms(ayar->periyot_ms);   // üretim aralığı kadar bekle

        // uyurken süre dolmuş olabilir, o zaman boşuna sayı üretmeyelim
        if (!atomic_load(&g_calisiyor))
            break;

        // sayının son 5 basamağı sıra numarası, baş tarafı üreticinin numarası.
        // 60 saniyelik deneyde bir üretici en fazla birkaç bin sayı üretiyor,
        // 5 basamak yetiyor. Çok uzun çalıştırırsak sıra 99999 u geçince
        // sayının başı karışır ama int taşmıyor.
        int deger = numara * 100000 + sayac + 1;

        // guvenli_ekle -1 döndüyse program kapanıyor demek, tampon doluyken
        // beklerken kapanış için uyandırılmışız
        if (guvenli_ekle(hedef, deger, b->no) != 0)
            break;
        sayac++;
    }

    log_yaz(ayar->id, "bitti, %d sayı üretti", sayac);
    return NULL;
}
