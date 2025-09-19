# Kartezyen Robot - Arduino + PyQt6 Arayüz

Bu proje, 3 eksenli A4988 step sürücülerle çalışan bir Kartezyen robotu Arduino tarafındaki seri komutlarla kontrol eder. `pyqt6_gui.py` ile Windows üzerinde basit ve şık bir PyQt6 arayüzü üzerinden Arduino'ya komut gönderebilirsiniz.

## Kurulum

1) Python 3.10+ kurulu olmalı
2) Gerekli paketleri yükleyin:

```bash
pip install -r requirements.txt
```

## Arduino

`sketch_sep19a.ino` dosyasını Arduino IDE ile açıp yükleyin. Seri hız 9600 baud.

Desteklenen komutlar:

- 1/2/3: eksen seç (Y/X/Z)
- d/a/w: ileri/geri/dur
- Z####: hız (µs), örn. `Z0200`, `Z1800` (min=0150, max=4000)
- R/T: kayıt başlat/durdur
- P/Q/S: oynat/ters/durdur
- L: loop toggle, V: bilgi

## PyQt6 Arayüzü Çalıştırma

```bash
python pyqt6_gui.py
```

Arayüzde:

- Bağlantı: port seç, baud gir (9600), Bağlan/Kes
- Eksen & Hareket: eksen seç, İleri/Geri/Dur
- Hız: µs cinsinden değer gir, Gönder → `Z####`
- Kayıt & Oynatma: R/T/P/Q/S, Loop (L), Bilgi (V)
- Seri Monitör: Arduino çıktıları ve gönderilen komutlar

Not: Arduino tarafında `L` komutu toggle çalışır. Arayüzdeki işaret kutusu yalnızca komutu göndermek içindir.