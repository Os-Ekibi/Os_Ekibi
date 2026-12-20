/*
 * producer.h
 * Üretici thread'in fonksiyonu.
 *
 * B241210074 1-A İlhan DALÇEK
 */
#ifndef PRODUCER_H
#define PRODUCER_H

// Üretici thread bu fonksiyonu çalıştırıyor. arg olarak main'de hazırlanan
// ThreadBaglam geliyor. Program kapanana kadar belli aralıklarla sayı üretip
// tampona ekliyor.
void *uretici_calis(void *arg);

#endif
