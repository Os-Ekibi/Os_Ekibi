/*
 * deadlock_scenario.h
 * Deney 3'te kilitlenmeyi bilerek oluşturan iki kilitli tüketici thread'in
 * fonksiyonu. Yapılandırmada A+B>C1 şeklinde yazılan tüketiciler bunu
 * kullanıyor.
 *
 * B241210016 1-A Kerem EROL
 */
#ifndef DEADLOCK_SCENARIO_H
#define DEADLOCK_SCENARIO_H

// İki kilitli tüketici thread'in çalıştırdığı fonksiyon. arg olarak main'in
// hazırladığı ThreadBaglam yapısını alıyor. Program kapanana kadar iki tamponun
// kilidini yapılandırmadaki sırayla alıp her birinden bir sayı tüketiyor.
void *iki_kilitli_calis(void *arg);

#endif
