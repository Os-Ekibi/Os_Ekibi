/*
 * deadlock.c
 * Kilitlenmeyi bulan, çözen ve sonda özetini yazan modül.
 *
 * sync.c her kilit olayında dl_ ile başlayan fonksiyonları çağırıyor. Biz de
 * bunlarla kim hangi kilidi tutuyor, kim neyi bekliyor diye bir tablo
 * tutuyoruz. İzleyici thread 100 ms'de bir bu tablonun kopyasını alıp
 * şunlara bakıyor:
 *
 *   Döngüsel bekleme: Tablodan bekleme grafiğini çıkarıyoruz. T1, T2'nin
 *   tuttuğu kilidi bekliyorsa T1'den T2'ye ok çiziyoruz. Okları takip edince
 *   aynı thread'e geri geliyorsak bu thread'ler birbirini sonsuza kadar
 *   bekler, yani kilitlenme var demektir. Döngüyü DFS ile arıyoruz.
 *
 *   Tıkanma: Kilit döngüsü olmasa bile bütün thread'ler uzun süredir
 *   bekliyorsa program ilerleyemiyor demektir. Mesela bütün tamponlar dolu
 *   ve herkes yer bekliyorsa.
 *
 *   Bloke thread: 1 saniyeden fazla bekleyen thread.
 *
 *   Kaynak çekişmesi: Aynı kilidi aynı anda en az 2 thread bekliyorsa.
 *
 * Döngü bulununca içindeki thread'lerden birini kurban seçiyoruz. Kurban
 * beklediği kilidi almaktan vazgeçip elindeki kilidi bırakıyor, böylece
 * döngü açılıyor ve diğerleri devam edebiliyor.
 *
 * B241210016 1-A Kerem EROL
 */
#include "deadlock.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "common/utils.h"
#include "logger.h"
#include "sistem.h"

#define KONTROL_ARALIGI 100    // izleyici kaç ms'de bir kontrol yapıyor
#define BLOKE_SINIRI    1000   // bundan uzun bekleyen thread'e bloke diyoruz, ms
#define UYARI_ARALIGI   1000   // aynı thread ya da kilit için en fazla saniyede bir uyarı
#define CEKISME_SINIRI  2      // bir kilidi en az bu kadar thread bekliyorsa çekişme var
#define METIN_BOYU      400    // döngü yazısının sığacağı yer, çok uzun döngüde sonu kesilir

// Her thread için tuttuğumuz bilgiler
typedef struct {
    int kaynak;             // beklediği tampon, beklemiyorsa YOK
    BeklemeTuru tur;        // kilit mi, yer mi, veri mi bekliyor
    double baslangic;       // beklemeye ne zaman başladı, ms
    int kurban;             // kurban seçildiyse ve daha haberi yoksa 1
    int kurban_sayisi;      // şu ana kadar kaç kere kurban oldu
} ThreadDurumu;

// Her tamponun kilidi için tuttuğumuz bilgiler, sayaçlar en sonda özete yazılıyor
typedef struct {
    int sahip;              // kilidi tutan thread, kimse tutmuyorsa YOK
    int bekleyen;           // şu an bu kilidi kaç thread bekliyor
    int en_cok_bekleyen;    // aynı anda en fazla kaç thread bekledi
    long toplam_bekleme;    // kilit doluyken kaç kere istendi
} KaynakDurumu;

// Her şeyi tek struct'ta topladık, böylece izleyici tek atamayla
// bütün tablonun kopyasını alabiliyor
typedef struct {
    int thread_sayisi;
    int kaynak_sayisi;
    ThreadDurumu threadler[MAKS_THREAD];
    KaynakDurumu kaynaklar[MAKS_TAMPON];
    int dongu_sayisi;       // bulunan kilit döngüsü sayısı
    int tikanma_sayisi;     // bulunan tıkanma sayısı
    double en_uzun_bekleme; // en uzun süren bekleme, ms
    int en_uzun_thread;     // o beklemeyi yapan thread, hiç bekleme yoksa YOK
    int en_uzun_kaynak;     // hangi tamponu bekledi
    BeklemeTuru en_uzun_tur;
} Tablo;

static Tablo tablo;

// Tabloyu koruyan kilit. Bunu tutarken başka kilit almıyoruz ve log yazmıyoruz,
// yoksa kilitlenmeyi bulan modülün kendisi kilitlenebilirdi.
static pthread_mutex_t tablo_kilidi = PTHREAD_MUTEX_INITIALIZER;

static void tabloyu_kilitle(void)
{
    if (pthread_mutex_lock(&tablo_kilidi) != 0)
        hata_cik("kilitlenme tablosunun kilidi alınamadı");
}

static void tabloyu_ac(void)
{
    if (pthread_mutex_unlock(&tablo_kilidi) != 0)
        hata_cik("kilitlenme tablosunun kilidi bırakılamadı");
}

// Logda numara yerine P1, A gibi adları yazmak için. Ayarlar thread'ler
// başladıktan sonra değişmiyor, o yüzden okurken kilit almadık.
static const char *thread_adi(int thread_no)
{
    return g_ayarlar.threadler[thread_no].id;
}

static char kaynak_adi(int kaynak_no)
{
    return g_ayarlar.tamponlar[kaynak_no].ad;
}

// Log satırında tampon adından sonra yazılacak kısım
static const char *bekleme_yazisi(BeklemeTuru tur)
{
    if (tur == BEKLEME_KILIT)
        return "kilidini";
    return tur == BEKLEME_YER ? "tamponunda yer" : "tamponunda veri";
}

// Thread'in bekleme kaydını siler, bekleme en uzunsa özet için kaydeder.
// Thread zaten beklemiyorsa bir şey yapmaz. Tablo kilidi tutulurken çağrılmalı.
static void beklemeyi_kapat(int thread_no)
{
    ThreadDurumu *t = &tablo.threadler[thread_no];

    if (t->kaynak == YOK)
        return;

    double sure = simdi_ms() - t->baslangic;
    if (sure > tablo.en_uzun_bekleme) {
        tablo.en_uzun_bekleme = sure;
        tablo.en_uzun_thread = thread_no;
        tablo.en_uzun_kaynak = t->kaynak;
        tablo.en_uzun_tur = t->tur;
    }

    if (t->tur == BEKLEME_KILIT)
        tablo.kaynaklar[t->kaynak].bekleyen--;
    t->kaynak = YOK;
    t->kurban = 0;
}

void dl_baslat(int thread_sayisi, int kaynak_sayisi)
{
    tabloyu_kilitle();
    memset(&tablo, 0, sizeof(tablo));
    tablo.thread_sayisi = thread_sayisi;
    tablo.kaynak_sayisi = kaynak_sayisi;
    tablo.en_uzun_thread = YOK;

    // 0 da geçerli bir numara olduğu için boş yerlere YOK yazıyoruz
    for (int i = 0; i < MAKS_THREAD; i++)
        tablo.threadler[i].kaynak = YOK;
    for (int i = 0; i < MAKS_TAMPON; i++)
        tablo.kaynaklar[i].sahip = YOK;
    tabloyu_ac();
}

void dl_bekliyor(int thread_no, int kaynak_no, BeklemeTuru tur)
{
    tabloyu_kilitle();
    ThreadDurumu *t = &tablo.threadler[thread_no];
    KaynakDurumu *k = &tablo.kaynaklar[kaynak_no];

    beklemeyi_kapat(thread_no);   // eski kayıt kaldıysa bekleyen sayısı şaşmasın
    t->kaynak = kaynak_no;
    t->tur = tur;
    t->baslangic = simdi_ms();

    if (tur == BEKLEME_KILIT) {
        k->bekleyen++;

        // Bu fonksiyon kilit boşken de çağrılıyor, o zaman thread kilidi hemen
        // alıyor. Çekişme saymak için kilidin başkasında olması lazım.
        if (k->sahip != YOK) {
            k->toplam_bekleme++;
            if (k->bekleyen > k->en_cok_bekleyen)
                k->en_cok_bekleyen = k->bekleyen;
        }
    }
    tabloyu_ac();
}

void dl_aldi(int thread_no, int kaynak_no)
{
    tabloyu_kilitle();
    beklemeyi_kapat(thread_no);
    tablo.kaynaklar[kaynak_no].sahip = thread_no;
    tabloyu_ac();
}

void dl_birakti(int thread_no, int kaynak_no)
{
    tabloyu_kilitle();
    // Thread sadece kendi kaydını silebilsin, kilidi bu arada başkası
    // aldıysa onun kaydı silinmesin
    if (tablo.kaynaklar[kaynak_no].sahip == thread_no)
        tablo.kaynaklar[kaynak_no].sahip = YOK;
    tabloyu_ac();
}

void dl_bekleme_bitti(int thread_no)
{
    tabloyu_kilitle();
    beklemeyi_kapat(thread_no);
    tabloyu_ac();
}

int dl_kurban_mi(int thread_no)
{
    tabloyu_kilitle();
    int kurban = tablo.threadler[thread_no].kurban;

    // Kurban artık kilidi beklemiyor. İşareti ve bekleme kaydını aynı anda
    // siliyoruz. Yoksa izleyici tam o arada bakarsa thread hala bekliyor gibi
    // görünür ve aynı döngüyü iki kere sayardık.
    if (kurban)
        beklemeyi_kapat(thread_no);
    tabloyu_ac();
    return kurban;
}

int dl_kilitlenme_sayisi(void)
{
    tabloyu_kilitle();
    int sayi = tablo.dongu_sayisi + tablo.tikanma_sayisi;
    tabloyu_ac();
    return sayi;
}

// Bekleme grafiğinde thread'den çıkan ok hangi thread'e gidiyor onu döner,
// yani beklediği kilidi o an kim tutuyorsa onu. Ok yoksa YOK döner. Yer ya da
// veri bekleyen thread'i belli biri değil, tampona ekleyen ya da tampondan alan
// herhangi biri uyandırabilir. O yüzden bu beklemeleri grafiğe koymadık.
static int kimi_bekliyor(const Tablo *d, int thread_no)
{
    const ThreadDurumu *t = &d->threadler[thread_no];

    if (t->kaynak == YOK || t->tur != BEKLEME_KILIT)
        return YOK;
    return d->kaynaklar[t->kaynak].sahip;
}

// DFS yaparken her thread'e koyduğumuz işaret
typedef enum {
    GEZILMEDI = 0,
    YOLDA,      // şu an gezdiğimiz yolun üstünde
    BITTI       // buradan sonrasına zaten bakıldı
} Isaret;

// Verilen thread'den başlayıp okları takip ederek döngü arar. Yolda
// geçtiğimiz bir thread'e tekrar gelirsek döngü bulduk demektir. Döngüdeki
// thread'leri sırayla dongu dizisine yazar, kaç tane olduğunu döner. Döngü
// yoksa 0 döner.
//
// BITTI işaretli thread'e gelince durmak yeterli, oradan sonrasına önceden
// bakmıştık. Böylece her thread'den bir kere geçiyoruz ve aynı döngüyü başka
// bir thread'den başlayınca tekrar bulmuyoruz. Bir thread aynı anda tek kilit
// bekleyebiliyor ve kilidin tek sahibi var, yani her thread'den en fazla bir
// ok çıkıyor. Dallanma olmadığı için recursive yazmadık, while yetti.
static int dongu_ara(const Tablo *d, int baslangic, Isaret *isaret, int *dongu)
{
    int yol[MAKS_THREAD];
    int n = 0;
    int t = baslangic;

    while (t != YOK && isaret[t] == GEZILMEDI) {
        isaret[t] = YOLDA;
        yol[n++] = t;
        t = kimi_bekliyor(d, t);
    }

    // Yol döngünün dışından başlamış olabilir. Mesela C5 -> C1 -> C2 -> C1
    // yolunda döngü C1'den başlıyor, C5 sadece bekliyor. O yüzden tekrar
    // geldiğimiz thread'e kadar olan kısmı atlıyoruz.
    int uzunluk = 0;
    if (t != YOK && isaret[t] == YOLDA) {
        int i = 0;
        while (yol[i] != t)
            i++;
        for (; i < n; i++)
            dongu[uzunluk++] = yol[i];
    }

    for (int i = 0; i < n; i++)
        isaret[yol[i]] = BITTI;
    return uzunluk;
}

// Metnin sonuna printf gibi ekleme yapar, yer kalmazsa sığdığı kadar yazar.
static void metne_ekle(char *metin, const char *bicim, ...)
{
    size_t n = strlen(metin);
    va_list arg;

    va_start(arg, bicim);
    vsnprintf(metin + n, METIN_BOYU - n, bicim, arg);
    va_end(arg);
}

// Bulunan döngüyü sayar, kurban seçer ve ikisini de ekrana yazar. Kurban
// olarak döngüde şu ana kadar en az kurban olan thread'i seçiyoruz, eşitse
// numarası büyük olanı. İlk başta hep en büyük numaralıyı seçiyorduk ama o
// thread sürekli geri çekilip hiç iş yapamadı, yani açlık oluştu.
static void donguyu_coz(const Tablo *d, const int *dongu, int uzunluk)
{
    int kurban = dongu[0];

    for (int i = 0; i < uzunluk; i++) {
        // Bu döngüyü önceki kontrolde bulmuşuz, kurban daha geri çekilmemiş.
        // Aynı kilitlenmeyi iki kere saymıyoruz.
        if (d->threadler[dongu[i]].kurban)
            return;

        int sayi = d->threadler[dongu[i]].kurban_sayisi;
        int en_az = d->threadler[kurban].kurban_sayisi;
        if (sayi < en_az || (sayi == en_az && dongu[i] > kurban))
            kurban = dongu[i];
    }

    // Kopyayı aldıktan sonra döngü kendi kendine açılamaz. Tek istisna
    // programın kapanması, o zaman da işaretin bir zararı yok.
    tabloyu_kilitle();
    tablo.threadler[kurban].kurban = 1;
    tablo.threadler[kurban].kurban_sayisi++;
    tablo.dongu_sayisi++;
    int sira = tablo.dongu_sayisi + tablo.tikanma_sayisi;
    tabloyu_ac();

    // önce C1 -> C2 -> C1 diye thread'ler, sonra aynı sırayla bekledikleri kilitler
    char metin[METIN_BOYU] = "";
    for (int i = 0; i < uzunluk; i++)
        metne_ekle(metin, "%s -> ", thread_adi(dongu[i]));
    metne_ekle(metin, "%s, beklenen kilitler:", thread_adi(dongu[0]));
    for (int i = 0; i < uzunluk; i++)
        metne_ekle(metin, " %c", kaynak_adi(d->threadler[dongu[i]].kaynak));

    log_onemli("DL", "!!! KİLİTLENME #%d: %s", sira, metin);
    log_onemli("DL", "KURTARMA: %s kurban seçildi, %c kilidinden vazgeçip elindekini bırakacak",
               thread_adi(kurban), kaynak_adi(d->threadler[kurban].kaynak));
}

// Her thread'den başlayarak bekleme grafiğinde döngü arar. Birbirinden
// bağımsız birkaç döngü varsa hepsini ayrı ayrı bulup çözüyor.
static void donguleri_kontrol_et(const Tablo *d)
{
    Isaret isaret[MAKS_THREAD] = { GEZILMEDI };
    int dongu[MAKS_THREAD];

    for (int i = 0; i < d->thread_sayisi; i++) {
        int uzunluk = dongu_ara(d, i, isaret, dongu);
        if (uzunluk > 0)
            donguyu_coz(d, dongu, uzunluk);
    }
}

// Bütün thread'ler BLOKE_SINIRI'ndan uzun süredir bekliyorsa tıkanma var.
// Periyodu kadar uyuyan thread'i bekliyor saymıyoruz, uyanınca devam edecek.
// Tıkanma sürdüğü sürece bir kere sayıyoruz. Burada kurtarma yapmıyoruz,
// çünkü bir kilidi bırakmak dolu ya da boş tamponu değiştirmez. Sadece
// kullanıcıya haber veriyoruz.
static void tikanmayi_kontrol_et(const Tablo *d, double simdi)
{
    static int suruyor = 0;   // bunu sadece izleyici thread kullanıyor

    for (int i = 0; i < d->thread_sayisi; i++) {
        const ThreadDurumu *t = &d->threadler[i];
        if (t->kaynak == YOK || simdi - t->baslangic < BLOKE_SINIRI) {
            suruyor = 0;
            return;
        }
    }
    if (suruyor)
        return;
    suruyor = 1;

    tabloyu_kilitle();
    tablo.tikanma_sayisi++;
    int sira = tablo.dongu_sayisi + tablo.tikanma_sayisi;
    tabloyu_ac();

    log_onemli("DL", "!!! TIKANMA #%d: %d thread'in hepsi 1 saniyeden uzun süredir bekliyor",
               sira, d->thread_sayisi);
}

// 1 saniyeden uzun bekleyen thread'leri loga yazar. Aynı thread için en fazla
// saniyede bir satır yazıyoruz, yoksa her 100 ms'de aynı satır tekrar gelirdi.
static void blokeleri_kontrol_et(const Tablo *d, double simdi, double *son_uyari)
{
    for (int i = 0; i < d->thread_sayisi; i++) {
        const ThreadDurumu *t = &d->threadler[i];
        double sure = simdi - t->baslangic;

        if (t->kaynak == YOK || sure < BLOKE_SINIRI || simdi - son_uyari[i] < UYARI_ARALIGI)
            continue;
        son_uyari[i] = simdi;
        log_yaz("DL", "BLOKE: %s %.1f saniyedir %c %s bekliyor", thread_adi(i), sure / 1000,
                kaynak_adi(t->kaynak), bekleme_yazisi(t->tur));
    }
}

// Aynı anda birden fazla thread'in beklediği kilitleri loga yazar, bunda da
// aynı kilit için en fazla saniyede bir satır yazıyoruz
static void cekismeleri_kontrol_et(const Tablo *d, double simdi, double *son_uyari)
{
    for (int i = 0; i < d->kaynak_sayisi; i++) {
        const KaynakDurumu *k = &d->kaynaklar[i];

        if (k->sahip == YOK || k->bekleyen < CEKISME_SINIRI || simdi - son_uyari[i] < UYARI_ARALIGI)
            continue;
        son_uyari[i] = simdi;
        log_yaz("DL", "ÇEKİŞME: %s thread'inin tuttuğu %c kilidini %d thread bekliyor",
                thread_adi(k->sahip), kaynak_adi(i), k->bekleyen);
    }
}

void *dl_izleyici_calis(void *arg)
{
    (void)arg;

    // En son ne zaman uyarı yazdık. İlk uyarı hemen çıkabilsin diye eksiden başlattık.
    double bloke_uyarisi[MAKS_THREAD];
    double cekisme_uyarisi[MAKS_TAMPON];
    for (int i = 0; i < MAKS_THREAD; i++)
        bloke_uyarisi[i] = -UYARI_ARALIGI;
    for (int i = 0; i < MAKS_TAMPON; i++)
        cekisme_uyarisi[i] = -UYARI_ARALIGI;

    log_yaz("DL", "izleyici başladı, %d ms'de bir kontrol edecek", KONTROL_ARALIGI);

    while (1) {
        uyu_ms(KONTROL_ARALIGI);

        // kapanışta herkes beklemeyi bırakıyor, kontrol etmeye gerek kalmıyor
        if (!atomic_load(&g_calisiyor))
            break;

        // Kontrolleri tablonun kopyası üzerinde yapıyoruz. Asıl tabloyu sadece
        // kopyalarken kilitliyoruz. Böylece izleyici grafiği gezerken ya da log
        // yazarken diğer thread'ler beklemiyor ve ölçümler bozulmuyor.
        tabloyu_kilitle();
        Tablo kopya = tablo;
        double simdi = simdi_ms();
        tabloyu_ac();

        donguleri_kontrol_et(&kopya);
        tikanmayi_kontrol_et(&kopya, simdi);
        blokeleri_kontrol_et(&kopya, simdi, bloke_uyarisi);
        cekismeleri_kontrol_et(&kopya, simdi, cekisme_uyarisi);
    }

    log_yaz("DL", "izleyici bitti");
    return NULL;
}

void dl_kapat(void)
{
    // thread'ler bittiği için tabloyu değiştiren kimse yok ama özeti yazarken
    // kilit tutmamak için burada da kopyasını alıyoruz
    tabloyu_kilitle();
    Tablo d = tablo;
    memset(&tablo, 0, sizeof(tablo));
    tabloyu_ac();

    log_onemli("DL", "kilitlenme özeti: %d döngü, %d tıkanma", d.dongu_sayisi, d.tikanma_sayisi);

    int en_cok = YOK;   // en çok çekişilen kilit, hiç beklenmediyse YOK
    for (int i = 0; i < d.kaynak_sayisi; i++) {
        const KaynakDurumu *k = &d.kaynaklar[i];
        log_onemli("DL", "%c kilidi %ld kez beklendi, aynı anda en çok %d thread bekledi",
                   kaynak_adi(i), k->toplam_bekleme, k->en_cok_bekleyen);
        if (k->toplam_bekleme > 0 &&
            (en_cok == YOK || k->toplam_bekleme > d.kaynaklar[en_cok].toplam_bekleme))
            en_cok = i;
    }

    if (en_cok != YOK)
        log_onemli("DL", "en çok çekişilen kaynak: %c kilidi", kaynak_adi(en_cok));
    if (d.en_uzun_thread != YOK)
        log_onemli("DL", "en uzun bekleme: %s %.0f ms boyunca %c %s bekledi",
                   thread_adi(d.en_uzun_thread), d.en_uzun_bekleme,
                   kaynak_adi(d.en_uzun_kaynak), bekleme_yazisi(d.en_uzun_tur));
}
