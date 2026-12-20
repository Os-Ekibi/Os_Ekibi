/*
 * consumer.c
 * Tüketici thread'in yaptığı iş.
 *
 * Tüketici tampondan bir sayı alıyor, sonra periyodu kadar bekleyip o sayıyı
 * işliyormuş gibi yapıyor. Tampon boşsa guvenli_cikar içinde yeni sayı gelene
 * kadar bekliyor. B>C3>A gibi zincirli tüketici de aldığı sayıya kendi
 * numarasını ekleyip çıkış tamponuna koyuyor, yani hem tüketici hem üretici
 * gibi çalışıyor. Mesela C3 200005 i alınca A'ya 200008 olarak geçiyor, böyle
 * yapınca logda sayının hangi tüketicilerden geçtiği belli oluyor.
 *
 * "tüketti" ve "üretti" satırlarını guvenli_cikar ile guvenli_ekle yazıyor,
 * bu dosya sadece thread başladı ve bitti satırlarını yazıyor.
 *
 * B241210074 1-A İlhan DALÇEK
 */
#include "consumer.h"

#include <stdatomic.h>
#include <stddef.h>
#include <stdlib.h>

#include "common/utils.h"
#include "logger.h"
#include "sistem.h"
#include "sync.h"

void *tuketici_calis(void *arg)
{
    ThreadBaglam *b = arg;
    const ThreadAyar *ayar = b->ayar;
    Tampon *kaynak = &g_tamponlar[ayar->giris];
    Tampon *hedef = NULL;     // sadece zincirli tüketicide doluyor
    int numara = atoi(ayar->id + 1);   // C3 deki 3, sayıya bunu ekliyoruz
    int alinan = 0;           // tampondan kaç sayı aldı
    int aktarilan = 0;        // zincirliyse öbür tampona kaç sayı ekledi

    if (ayar->cikis != YOK) {
        hedef = &g_tamponlar[ayar->cikis];
        log_yaz(ayar->id, "başladı, %c tamponundan alıp %c tamponuna aktaracak, periyot %d ms",
                g_ayarlar.tamponlar[ayar->giris].ad, g_ayarlar.tamponlar[ayar->cikis].ad,
                ayar->periyot_ms);
    } else {
        log_yaz(ayar->id, "başladı, %c tamponundan tüketecek, periyot %d ms",
                g_ayarlar.tamponlar[ayar->giris].ad, ayar->periyot_ms);
    }

    while (atomic_load(&g_calisiyor)) {
        int deger;

        // -1 döndüyse program kapanıyor, boş tamponda beklerken uyandırıldık
        if (guvenli_cikar(kaynak, &deger, b->no) != 0)
            break;
        alinan++;

        // işlem süresi, bu sırada elimizde hiç kilit yok
        uyu_ms(ayar->periyot_ms);

        // zincirli tüketici çıkış tamponuna ancak giriş tamponunun kilidini
        // bıraktıktan sonra ekliyor, guvenli_cikar burda çoktan bitmiş oluyor.
        // İki kilidi aynı anda tutsaydık A>B>A döngüsünde biri A'yı tutup B'yi,
        // öbürü B'yi tutup A'yı bekleyebilirdi ve kilitlenme olurdu.
        if (hedef) {
            if (guvenli_ekle(hedef, deger + numara, b->no) != 0)
                break;
            aktarilan++;
        }
    }

    if (hedef)
        log_yaz(ayar->id, "bitti, %d sayı tüketti, %d sayı aktardı", alinan, aktarilan);
    else
        log_yaz(ayar->id, "bitti, %d sayı tüketti", alinan);
    return NULL;
}
