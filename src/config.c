/*
 * config.c
 * Config dosyasını okuyup Ayarlar struct'ını dolduruyor.
 *
 * Dosyayı satır satır okuyoruz. Her satırda önce yorumu ve boşlukları siliyoruz,
 * sonra satırın neye benzediğine bakıp tampon, süre, periyot ya da bağlantı
 * satırı olarak işliyoruz. Satırların sırası serbest olduğu için bir bağlantı
 * satırında daha tanımlanmamış bir tampon geçebiliyor. O yüzden bağlantılardaki
 * tampon harflerini önce ayrı dizilerde tutuyoruz. Dosya bitince harfleri
 * indekse çeviriyoruz, eksik bir şey kalmış mı ona da o zaman bakıyoruz.
 *
 * Hata mesajlarını "dosya:satır: HATA: ..." diye yazıyoruz ki kullanıcı
 * hatanın kaçıncı satırda olduğunu direkt görsün.
 *
 * B241210074 1-A İlhan DALÇEK
 */
#include "config.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SATIR_BOYU    256      // bir satır en fazla bu kadar, satır sonu ve '\0' da dahil
#define MAKS_KAPASITE 100000   // bir tampona verilebilecek en büyük kapasite
#define MAKS_PERIYOT  60000    // en büyük periyot, ms
#define MAKS_SURE     3600     // en uzun çalışma süresi, saniye

// hata mesajlarında lazım olan bilgiler
static const char *dosya_adi;
static int satir_no;                   // şu an kaçıncı satırdayız
static char satir_metni[SATIR_BOYU];   // boşlukları silinmiş satır, hata mesajında gösteriyoruz

// Her thread'in bağlantı satırındaki tampon harfleri. Dosya bitince bunları
// indekse çeviriyoruz. 0 kalan alan o thread'in kullanmadığı alan demek.
static char giris_harfi[MAKS_THREAD];
static char giris2_harfi[MAKS_THREAD];
static char cikis_harfi[MAKS_THREAD];

// Bir şeyin kaçıncı satırda tanımlandığı. Aynı şey iki kere yazılırsa ilkinin
// yerini söylemek için ve dosya bitince eksikleri bulmak için tutuyoruz.
// 0 ise daha tanımlanmamış demek.
static int baglanti_satiri[MAKS_THREAD];
static int periyot_satiri[MAKS_THREAD];
static int tampon_satiri[MAKS_TAMPON];
static int sure_satiri;

// Hatayı "dosya:satır: HATA: mesaj" diye stderr'e yazıyor. satir 0 ise hata
// belli bir satırla ilgili değil, o zaman satır numarasını yazmıyoruz.
static void hata(int satir, const char *bicim, ...)
{
    va_list arg;

    if (satir > 0)
        fprintf(stderr, "%s:%d: HATA: ", dosya_adi, satir);
    else
        fprintf(stderr, "%s: HATA: ", dosya_adi);

    va_start(arg, bicim);
    vfprintf(stderr, bicim, arg);
    va_end(arg);
    fputc('\n', stderr);
}

// Dosya okundu ama garip bir durum var. Program yine çalışıyor, sadece
// kullanıcıya haber veriyoruz.
static void uyari(const char *bicim, ...)
{
    va_list arg;

    fprintf(stderr, "%s: UYARI: ", dosya_adi);
    va_start(arg, bicim);
    vfprintf(stderr, bicim, arg);
    va_end(arg);
    fputc('\n', stderr);
}

// "//" dan sonrasını ve bütün boşlukları siliyor, o yüzden "P1 > A" ile "P1>A"
// aynı okunuyor. Dosya Windows'ta yazıldıysa satır sonunda kalan \r de burda
// gidiyor.
static void temizle(char *s)
{
    char *yorum = strstr(s, "//");
    if (yorum)
        *yorum = '\0';

    // boşluk olmayan karakterleri satırın başına doğru kaydırıyoruz
    char *yaz = s;
    for (char *p = s; *p; p++)
        if (!isspace((unsigned char)*p))
            *yaz++ = *p;
    *yaz = '\0';
}

// Metin sadece rakamsa sayıyı dönüyor, değilse -1. 9 basamaktan uzun sayıları
// int e sığmayabilir diye kabul etmiyoruz.
static int sayi_oku(const char *s)
{
    if (*s == '\0' || strlen(s) > 9)
        return -1;
    for (const char *p = s; *p; p++)
        if (!isdigit((unsigned char)*p))
            return -1;
    return atoi(s);
}

// metin A-Z arası tek bir büyük harfse geçerli bir tampon adıdır
static int tampon_adi_mi(const char *s)
{
    return s[0] >= 'A' && s[0] <= 'Z' && s[1] == '\0';
}

// Metin P12, C3 gibi bir thread adıysa ilk harfini, 'P' ya da 'C' yi
// dönüyor. Thread adı değilse 0 dönüyor.
static char thread_harfi(const char *s)
{
    if ((s[0] != 'P' && s[0] != 'C') || s[1] == '\0' || strlen(s) >= MAKS_ID)
        return 0;
    for (const char *p = s + 1; *p; p++)
        if (!isdigit((unsigned char)*p))
            return 0;
    return s[0];
}

// Bu addaki thread'in threadler dizisindeki yerini dönüyor. Thread ilk defa
// geçiyorsa dizinin sonuna yeni kayıt açıyor. Bir thread'in adı önce periyot
// satırında sonra bağlantı satırında geçebildiği için aramayı ve eklemeyi tek
// yerde yaptık. Dizide yer kalmadıysa -1 dönüyor.
static int thread_kaydi(Ayarlar *a, const char *id)
{
    for (int i = 0; i < a->thread_sayisi; i++)
        if (strcmp(a->threadler[i].id, id) == 0)
            return i;

    if (a->thread_sayisi == MAKS_THREAD) {
        hata(satir_no, "en fazla %d thread tanımlanabilir", MAKS_THREAD);
        return -1;
    }

    // numara 1 ile 999 arası olmalı. Üretilen sayılar bu numarayı taşıdığı için
    // çok büyük numara int'i taşırırdı. P01 gibi başında 0 olanlar da P1 ile
    // karışır diye kabul etmiyoruz.
    if (id[1] == '0' || strlen(id) > 4) {
        hata(satir_no, "%s: thread numarası 1 ile 999 arasında olmalı, başında 0 olmadan", id);
        return -1;
    }

    int i = a->thread_sayisi++;
    ThreadAyar *t = &a->threadler[i];
    strcpy(t->id, id);   // uzunluğuna thread_harfi de bakmıştık

    // türü şimdilik harfe göre veriyoruz, bağlantı satırı gelince kesinleşiyor
    t->tur = id[0] == 'P' ? TUR_URETICI : TUR_TUKETICI;
    t->giris = t->giris2 = t->cikis = YOK;
    t->periyot_ms = 0;
    giris_harfi[i] = giris2_harfi[i] = cikis_harfi[i] = 0;
    baglanti_satiri[i] = periyot_satiri[i] = 0;
    return i;
}

// Bağlantı satırındaki bilgiyi thread'in kaydına yazıyor. Tamponları şimdilik
// harf olarak tutuyoruz. Aynı thread için ikinci bir bağlantı satırı gelirse
// hata veriyor.
static int baglanti_kaydet(Ayarlar *a, const char *id, ThreadTuru tur,
                           char giris, char giris2, char cikis)
{
    int i = thread_kaydi(a, id);
    if (i < 0)
        return -1;

    if (baglanti_satiri[i]) {
        hata(satir_no, "%s için bağlantı %d. satırda zaten var", id, baglanti_satiri[i]);
        return -1;
    }
    a->threadler[i].tur = tur;
    giris_harfi[i] = giris;
    giris2_harfi[i] = giris2;
    cikis_harfi[i] = cikis;
    baglanti_satiri[i] = satir_no;
    return 0;
}

// A[22] gibi tampon satırını işliyor. Kapasiteyi okuyor, bu harfle daha önce
// tampon var mı bakıyor, yoksa listeye ekliyor.
static int tampon_oku(Ayarlar *a, char *s)
{
    char ad = s[0];

    // sondaki ] yi silince A[22 kalıyor, sayı da 3. karakterden başlıyor
    s[strlen(s) - 1] = '\0';
    int kapasite = sayi_oku(s + 2);

    if (kapasite == -1) {
        hata(satir_no, "%c tamponunun kapasitesi sayı olmalı", ad);
        return -1;
    }
    if (kapasite < 1 || kapasite > MAKS_KAPASITE) {
        hata(satir_no, "%c tamponunun kapasitesi 1 ile %d arasında olmalı", ad, MAKS_KAPASITE);
        return -1;
    }

    int i = tampon_indeksi(a, ad);
    if (i != YOK) {
        hata(satir_no, "%c tamponu %d. satırda zaten tanımlı", ad, tampon_satiri[i]);
        return -1;
    }

    // her harf bir kere tanımlanabildiği için 26 yı geçemiyor
    i = a->tampon_sayisi++;
    a->tamponlar[i].ad = ad;
    a->tamponlar[i].kapasite = kapasite;
    tampon_satiri[i] = satir_no;
    return 0;
}

// t:20 satırı, çalışma süresini saniye olarak kaydediyor
static int sure_oku(Ayarlar *a, const char *s)
{
    if (sure_satiri) {
        hata(satir_no, "t daha önce %d. satırda tanımlandı", sure_satiri);
        return -1;
    }

    int sure = sayi_oku(s);
    if (sure == -1) {
        hata(satir_no, "t sayı olmalı, örnek: t:60");
        return -1;
    }
    if (sure < 1 || sure > MAKS_SURE) {
        hata(satir_no, "t 1 ile %d saniye arasında olmalı", MAKS_SURE);
        return -1;
    }
    a->sure_sn = sure;
    sure_satiri = satir_no;
    return 0;
}

// P1:2 gibi periyot satırı. id iki noktanın solundaki thread adı, s de
// sağındaki sayı.
static int periyot_oku(Ayarlar *a, const char *id, const char *s)
{
    int periyot = sayi_oku(s);
    if (periyot == -1) {
        hata(satir_no, "%s için periyot sayı olmalı, örnek: %s:10", id, id);
        return -1;
    }
    if (periyot < 1 || periyot > MAKS_PERIYOT) {
        hata(satir_no, "%s için periyot 1 ile %d ms arasında olmalı", id, MAKS_PERIYOT);
        return -1;
    }

    int i = thread_kaydi(a, id);
    if (i < 0)
        return -1;
    if (periyot_satiri[i]) {
        hata(satir_no, "%s için periyot %d. satırda zaten var", id, periyot_satiri[i]);
        return -1;
    }
    a->threadler[i].periyot_ms = periyot;
    periyot_satiri[i] = satir_no;
    return 0;
}

// İçinde '>' olan bağlantı satırları. Satırı '>' lerden parçalara bölüyoruz.
// Kaç parça olduğuna ve parçaların ne olduğuna bakıp satırın bu dördünden
// hangisi olduğunu buluyoruz:
//   P1>A    solda üretici, sağda tampon
//   A>C1    solda tampon, sağda tüketici
//   A+B>C1  solda + ile iki tampon, sağda tüketici
//   B>C3>A  üç parça, ortada tüketici
static int baglanti_oku(Ayarlar *a, char *s)
{
    char *parca[3];
    int n = 0;

    // her '>' yerine '\0' koyunca her parça ayrı bir string oluyor
    for (;;) {
        if (n == 3) {
            hata(satir_no, "en fazla iki '>' kullanılabilir: %s", satir_metni);
            return -1;
        }
        parca[n++] = s;
        char *ok = strchr(s, '>');
        if (!ok)
            break;
        *ok = '\0';
        s = ok + 1;
    }

    // A>>C1 yazılırsa iki '>' arasında boş parça kalıyor
    for (int i = 0; i < n; i++) {
        if (parca[i][0] == '\0') {
            hata(satir_no, "'>' işaretinin iki tarafı da dolu olmalı: %s", satir_metni);
            return -1;
        }
    }

    // B>C3>A
    if (n == 3) {
        if (thread_harfi(parca[1]) != 'C' || !tampon_adi_mi(parca[0]) || !tampon_adi_mi(parca[2])) {
            hata(satir_no, "zincirli tüketici B>C3>A şeklinde yazılmalı: %s", satir_metni);
            return -1;
        }
        return baglanti_kaydet(a, parca[1], TUR_TUKETICI, parca[0][0], 0, parca[2][0]);
    }

    char *sol = parca[0];
    char *sag = parca[1];

    // P1>A, solda thread adı varsa o üretici olmak zorunda
    if (thread_harfi(sol)) {
        if (thread_harfi(sol) != 'P') {
            hata(satir_no, "%s tüketici, tampona üretemez: %s", sol, satir_metni);
            return -1;
        }
        if (!tampon_adi_mi(sag)) {
            hata(satir_no, "'%s' geçerli bir tampon adı değil", sag);
            return -1;
        }
        return baglanti_kaydet(a, sol, TUR_URETICI, 0, 0, sag[0]);
    }

    // solda thread adı yoksa sağda tüketici olmalı
    if (!thread_harfi(sag)) {
        hata(satir_no, "satırda P1, C2 gibi bir thread adı olmalı: %s", satir_metni);
        return -1;
    }
    if (thread_harfi(sag) != 'C') {
        hata(satir_no, "%s üretici, tampondan tüketemez: %s", sag, satir_metni);
        return -1;
    }

    // A>C1
    char *arti = strchr(sol, '+');
    if (!arti) {
        if (!tampon_adi_mi(sol)) {
            hata(satir_no, "'%s' geçerli bir tampon adı değil", sol);
            return -1;
        }
        return baglanti_kaydet(a, sag, TUR_TUKETICI, sol[0], 0, 0);
    }

    // A+B>C1, + nın yerine de '\0' koyup iki tampon adını ayırıyoruz
    *arti = '\0';
    char *ikinci = arti + 1;
    if (!tampon_adi_mi(sol) || !tampon_adi_mi(ikinci)) {
        hata(satir_no, "iki kilitli tüketici A+B>C1 şeklinde yazılmalı: %s", satir_metni);
        return -1;
    }
    if (sol[0] == ikinci[0]) {
        hata(satir_no, "iki kilitli tüketicinin tamponları farklı olmalı: %s", satir_metni);
        return -1;
    }
    return baglanti_kaydet(a, sag, TUR_IKI_KILITLI, sol[0], ikinci[0], 0);
}

// Boşlukları silinmiş satıra bakıp doğru fonksiyona gönderiyor. Boş kalan
// satırları, boş ya da sadece yorum olan satırları atlıyoruz.
static int satir_oku(Ayarlar *a, char *s)
{
    size_t n = strlen(s);

    if (n == 0)
        return 0;
    if (strchr(s, '>'))
        return baglanti_oku(a, s);

    // A[22] de ikinci karakter [ son karakter ] oluyor
    if (n >= 4 && s[1] == '[' && s[n - 1] == ']') {
        if (s[0] < 'A' || s[0] > 'Z') {
            hata(satir_no, "tampon adı A-Z arasında büyük harf olmalı: %s", satir_metni);
            return -1;
        }
        return tampon_oku(a, s);
    }

    // t:20 ya da P1:2, iki noktanın solunda t mi var thread adı mı ona bakıyoruz
    char *iki_nokta = strchr(s, ':');
    if (iki_nokta) {
        *iki_nokta = '\0';
        if (strcmp(s, "t") == 0)
            return sure_oku(a, iki_nokta + 1);
        if (thread_harfi(s))
            return periyot_oku(a, s, iki_nokta + 1);
    }

    hata(satir_no, "satır anlaşılamadı: %s", satir_metni);
    return -1;
}

// Bağlantı satırından kalan tampon harfini tamponlar dizisindeki sıraya
// çeviriyor. Harf 0 ise thread bu alanı kullanmıyor. O harfle hiç tampon
// tanımlanmamışsa hata veriyor.
static int harfi_cevir(const Ayarlar *a, int i, char harf, int *indeks)
{
    if (harf == 0) {
        *indeks = YOK;
        return 0;
    }
    *indeks = tampon_indeksi(a, harf);
    if (*indeks == YOK) {
        hata(baglanti_satiri[i], "%c tamponu tanımlanmamış", harf);
        return -1;
    }
    return 0;
}

// Dosyanın hepsi okununca çağrılıyor. Olması gereken her şey var mı bakıyor,
// tampon harflerini indekse çeviriyor, üreteni ya da tüketeni olmayan tampon
// varsa uyarı yazıyor.
static int son_kontrol(Ayarlar *a)
{
    if (!sure_satiri) {
        hata(0, "t tanımlanmamış, örnek: t:60");
        return -1;
    }
    if (a->tampon_sayisi == 0) {
        hata(0, "hiç tampon tanımlanmamış, örnek: A[10]");
        return -1;
    }
    if (a->thread_sayisi < 3) {   // ödevde en az 3 thread istiyor
        hata(0, "en az 3 thread olmalı, %d tane var", a->thread_sayisi);
        return -1;
    }

    // her thread'in hem bağlantısı hem periyodu olmalı
    for (int i = 0; i < a->thread_sayisi; i++) {
        ThreadAyar *t = &a->threadler[i];

        if (!baglanti_satiri[i]) {
            hata(periyot_satiri[i], "%s için bağlantı satırı yok", t->id);
            return -1;
        }
        if (!periyot_satiri[i]) {
            hata(baglanti_satiri[i], "%s için periyot yok, örnek: %s:10", t->id, t->id);
            return -1;
        }
        if (harfi_cevir(a, i, giris_harfi[i], &t->giris) ||
            harfi_cevir(a, i, giris2_harfi[i], &t->giris2) ||
            harfi_cevir(a, i, cikis_harfi[i], &t->cikis))
            return -1;
    }

    // üreteni olmayan tamponun tüketicileri sürekli bekler, tüketeni olmayan
    // tampon da dolunca üreticileri bekletir. Hata sayılmaz ama genelde yanlışlıkla
    // olur diye kullanıcıyı uyarıyoruz.
    for (int b = 0; b < a->tampon_sayisi; b++) {
        int ureten = 0, tuketen = 0;
        for (int i = 0; i < a->thread_sayisi; i++) {
            if (a->threadler[i].cikis == b)
                ureten++;
            if (a->threadler[i].giris == b || a->threadler[i].giris2 == b)
                tuketen++;
        }
        if (!ureten)
            uyari("%c tamponuna üreten yok", a->tamponlar[b].ad);
        if (!tuketen)
            uyari("%c tamponundan tüketen yok", a->tamponlar[b].ad);
    }
    return 0;
}

int ayarlari_oku(const char *dosya_yolu, Ayarlar *a)
{
    // önceki okumadan kalanları sıfırlıyoruz, testlerde bu fonksiyon arka arkaya çağrılıyor
    memset(a, 0, sizeof(*a));
    memset(tampon_satiri, 0, sizeof(tampon_satiri));
    sure_satiri = 0;
    satir_no = 0;
    dosya_adi = dosya_yolu;

    FILE *f = fopen(dosya_yolu, "r");
    if (!f) {
        fprintf(stderr, "%s: HATA: dosya açılamadı: %s\n", dosya_yolu, strerror(errno));
        return -1;
    }

    char satir[SATIR_BOYU];
    int sonuc = 0;

    while (fgets(satir, sizeof(satir), f)) {
        satir_no++;

        // satır diziye sığmadıysa sonunda \n olmuyor, yani satır çok uzun
        size_t n = strlen(satir);
        if (n == sizeof(satir) - 1 && satir[n - 1] != '\n' && !feof(f)) {
            hata(satir_no, "satır çok uzun, en fazla %d karakter olabilir", SATIR_BOYU - 2);
            sonuc = -1;
            break;
        }

        temizle(satir);
        strcpy(satir_metni, satir);   // satir_oku satırı bozuyor, hata mesajı için kopyasını alıyoruz
        if (satir_oku(a, satir) != 0) {
            sonuc = -1;
            break;
        }
    }
    if (sonuc == 0 && ferror(f)) {
        hata(0, "dosya okunamadı");
        sonuc = -1;
    }
    fclose(f);

    if (sonuc == 0)
        sonuc = son_kontrol(a);
    return sonuc;
}

int tampon_indeksi(const Ayarlar *a, char ad)
{
    for (int i = 0; i < a->tampon_sayisi; i++)
        if (a->tamponlar[i].ad == ad)
            return i;
    return YOK;
}

// thread türünü tabloya yazılacak yazıya çeviriyor
static const char *tur_yazisi(const ThreadAyar *t)
{
    if (t->tur == TUR_URETICI)
        return "üretici";
    if (t->tur == TUR_IKI_KILITLI)
        return "iki kilitli tüketici";
    return t->cikis != YOK ? "zincirli tüketici" : "tüketici";
}

// Metni yazıp genislik kadar yer kaplasın diye arkasına boşluk ekliyor.
// printf deki %-10s baytları saydığı için ç, ş gibi iki baytlık harflerde
// sütunlar kayıyordu, burda harflerin sadece ilk baytını sayıyoruz.
static void sutun(const char *s, int genislik)
{
    int harf = 0;

    for (const unsigned char *p = (const unsigned char *)s; *p; p++)
        if ((*p & 0xC0) != 0x80)
            harf++;
    fputs(s, stdout);
    for (; harf < genislik; harf++)
        putchar(' ');
}

void ayarlari_yazdir(const Ayarlar *a)
{
    printf("Çalışma süresi: %d sn\n", a->sure_sn);
    printf("Tamponlar:");
    for (int i = 0; i < a->tampon_sayisi; i++)
        printf(" %c[%d]", a->tamponlar[i].ad, a->tamponlar[i].kapasite);
    printf("\n\n");

    sutun("Thread", 8);
    sutun("Tür", 22);
    sutun("Giriş", 7);
    sutun("Çıkış", 7);
    printf("Periyot\n");

    // her thread için bir satır, adı, türü, aldığı ve verdiği tampon, periyodu
    for (int i = 0; i < a->thread_sayisi; i++) {
        const ThreadAyar *t = &a->threadler[i];
        char giris[8] = "-";
        char cikis[4] = "-";

        if (t->giris2 != YOK)
            sprintf(giris, "%c+%c", a->tamponlar[t->giris].ad, a->tamponlar[t->giris2].ad);
        else if (t->giris != YOK)
            sprintf(giris, "%c", a->tamponlar[t->giris].ad);
        if (t->cikis != YOK)
            sprintf(cikis, "%c", a->tamponlar[t->cikis].ad);

        sutun(t->id, 8);
        sutun(tur_yazisi(t), 22);
        sutun(giris, 7);
        sutun(cikis, 7);
        printf("%d ms\n", t->periyot_ms);
    }
    printf("\n");
    fflush(stdout);
}
