/*
 * utils.c
 * utils.h deki yardımcı fonksiyonların kodu.
 *
 * B241210074 1-A İlhan DALÇEK
 */
#include "common/utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

// Programın başladığı an. Buna sadece zaman_baslat yazıyor, o da thread'ler
// başlamadan çağrıldığı için kilide gerek yok.
static struct timespec baslangic;

void zaman_baslat(void)
{
    // CLOCK_MONOTONIC kullandık çünkü bilgisayarın saati değiştirilse bile bu
    // saat geri gitmiyor, süre ölçümleri bozulmuyor
    if (clock_gettime(CLOCK_MONOTONIC, &baslangic) != 0)
        hata_cik("saat okunamadı");
}

double simdi_ms(void)
{
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);

    // saniye farkını ve nanosaniye farkını ayrı ayrı ms'ye çevirip topluyoruz
    return (t.tv_sec - baslangic.tv_sec) * 1000.0 + (t.tv_nsec - baslangic.tv_nsec) / 1000000.0;
}

// Ödevde thread'lerin zamanlamasının sleep() ile yapılması isteniyor ama sleep
// saniye cinsinden çalışıyor, bizim periyotlar ise 10 ms gibi milisaniye
// değerleri. O yüzden aynı işi mikrosaniye cinsinden yapan usleep'i kullandık.
void uyu_ms(int ms)
{
    // usleep mikrosaniye alıyor ve 1 saniyeden büyük değer verilmemesi lazım,
    // o yüzden uzun beklemeleri 500 ms lik parçalara bölüyoruz
    while (ms > 0) {
        int parca = ms > 500 ? 500 : ms;
        usleep(parca * 1000);
        ms -= parca;
    }
}

void hata_cik(const char *mesaj)
{
    fprintf(stderr, "HATA: %s\n", mesaj);
    exit(1);
}
