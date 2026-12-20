/*
 * sistem.h
 * Bütün dosyaların ortak kullandığı değişkenler burda. Asıl tanımları main.c de,
 * burda sadece extern ile bildiriyoruz ki diğer dosyalar da görebilsin.
 *
 * B241210074 1-A İlhan DALÇEK
 */
#ifndef SISTEM_H
#define SISTEM_H

#include <stdatomic.h>

#include "buffer.h"
#include "config.h"

// pthread_create ile her thread'e bunu veriyoruz. Thread kendi numarasını ve
// ayarlarını buradan alıyor.
typedef struct {
    int no;                  // config dosyasındaki sırası, 0'dan başlıyor
    const ThreadAyar *ayar;  // bu thread'in ayarları
} ThreadBaglam;

// config dosyasından okunan ayarlar
extern Ayarlar g_ayarlar;

// Ortak tamponlar. Sırası g_ayarlar.tamponlar ile aynı, mesela dosyada ilk A
// yazıldıysa g_tamponlar[0] A tamponu oluyor.
extern Tampon g_tamponlar[MAKS_TAMPON];

// Program çalışırken 1, kapanırken 0 yapıyoruz. Bütün thread'ler döngüde buna
// bakıyor. Aynı anda bir sürü thread okuduğu için atomic yaptık.
extern atomic_int g_calisiyor;

#endif
