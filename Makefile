# Os_Ekibi, İşletim Sistemleri dönem projesi
#
# make             programı derliyor, bin/simulasyon oluşuyor
# make hizli_test  beş deneyi 10 ar saniye çalıştırıyor
# make deneyler    beş deneyi 3 er kere 60 saniye çalıştırıyor, çıktılar docs/deneyler/ciktilar a
# make clean       derlerken oluşan dosyaları siliyor
#
# B241210074 1-A İlhan DALÇEK

CC = gcc
CFLAGS = -Wall -Wextra -std=gnu11 -O2 -g -pthread -Isrc
LDFLAGS = -pthread

# deney dosyaları ve çıktıları docs/deneyler altında duruyor
DENEY = docs/deneyler

# src ve src/common altındaki bütün .c dosyalarını kendisi buluyor, yeni bir
# dosya ekleyince Makefile'ı değiştirmeye gerek yok. Her .c dosyası build
# klasörüne ayrı .o olarak derleniyor.
SRC = $(wildcard src/*.c src/common/*.c)
OBJ = $(patsubst src/%.c,build/%.o,$(SRC))
PROG = bin/simulasyon

.PHONY: all hizli_test deneyler clean

all: $(PROG)

# logs klasörünü de burda açıyoruz, yoksa log dosyası verince program onu açamıyor
$(PROG): $(OBJ)
	@mkdir -p bin logs
	$(CC) $(OBJ) -o $@ $(LDFLAGS)

# -MMD -MP ile her .c nin hangi .h ları kullandığı kaydediliyor, bir .h
# değişince ona bağlı dosyalar da tekrar derleniyor
build/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

# Deney dosyalarındaki t yi 10 yapıp logs klasörüne kopyalıyor ve kopyaları
# çalıştırıyor, asıl dosyalar değişmiyor. Bir deney dosyası daha yoksa
# onu atlıyor.
hizli_test: $(PROG)
	@mkdir -p logs
	@for d in 1 2 3 4 5; do \
	    f=$(DENEY)/deney$$d.cfg; \
	    if [ ! -f $$f ]; then echo "$$f yok, atlandı"; continue; fi; \
	    sed 's/^[[:space:]]*t[[:space:]]*:.*/t:10/' $$f > logs/hizli$$d.cfg; \
	    echo "--- Deney $$d, 10 saniye"; \
	    ./$(PROG) logs/hizli$$d.cfg logs/hizli$$d.log || exit 1; \
	done

# Her deney 3 kere çalışıyor. Ekrana çıkan özetler docs/deneyler/ciktilar a,
# bütün olaylar logs klasörüne yazılıyor. En sonda örnek config de bütün
# olaylarıyla bir kere çalıştırılıyor.
deneyler: $(PROG)
	@mkdir -p logs $(DENEY)/ciktilar
	@for d in 1 2 3 4 5; do \
	    f=$(DENEY)/deney$$d.cfg; \
	    if [ ! -f $$f ]; then echo "$$f yok, atlandı"; continue; fi; \
	    for k in 1 2 3; do \
	        echo "--- Deney $$d, $$k. koşu"; \
	        ./$(PROG) $$f logs/deney$${d}_$${k}.log | tee $(DENEY)/ciktilar/deney$${d}_$${k}.txt; \
	    done; \
	done
	./$(PROG) $(DENEY)/ornek.cfg > $(DENEY)/ciktilar/ornek.txt

clean:
	rm -rf build bin

# derleyicinin oluşturduğu bağımlılık dosyaları
-include $(OBJ:.o=.d)
