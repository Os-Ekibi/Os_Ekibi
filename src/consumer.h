/*
 * consumer.h
 * Tüketici thread'in fonksiyonu. Normal tüketici A>C1 de zincirli tüketici
 * B>C3>A da bunu kullanıyor. A+B>C1 gibi iki kilitli tüketici ise
 * deadlock_scenario.h de.
 *
 * B241210074 1-A İlhan DALÇEK
 */
#ifndef CONSUMER_H
#define CONSUMER_H

// Tüketici thread bu fonksiyonu çalıştırıyor. arg olarak main'de hazırlanan
// ThreadBaglam geliyor. Program kapanana kadar tampondan sayı alıp işliyor,
// zincirliyse sonucu öbür tampona ekliyor.
void *tuketici_calis(void *arg);

#endif
