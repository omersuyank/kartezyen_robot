import sys
import threading
from typing import Optional

from PyQt6.QtCore import Qt, QTimer
from PyQt6.QtGui import QAction, QTextCursor
from PyQt6.QtWidgets import (
    QApplication,
    QMainWindow,
    QWidget,
    QLabel,
    QPushButton,
    QComboBox,
    QSpinBox,
    QHBoxLayout,
    QVBoxLayout,
    QTextEdit,
    QGroupBox,
    QCheckBox,
    QMessageBox,
)

try:
    import serial  # type: ignore
    import serial.tools.list_ports  # type: ignore
except Exception:  # pragma: no cover
    serial = None  # type: ignore


class SerialClient:
    def __init__(self):
        self._ser: Optional[serial.Serial] = None if serial else None
        self._lock = threading.Lock()

    def list_ports(self) -> list[str]:
        if not serial:
            return []
        return [p.device for p in serial.tools.list_ports.comports()]

    def is_open(self) -> bool:
        return bool(self._ser and self._ser.is_open)

    def open(self, port: str, baud: int = 9600) -> bool:
        if not serial:
            return False
        try:
            self.close()
            self._ser = serial.Serial(port=port, baudrate=baud, timeout=0)
            return True
        except Exception:
            self._ser = None
            return False

    def close(self) -> None:
        if self._ser:
            try:
                self._ser.close()
            except Exception:
                pass
        self._ser = None

    def write_text(self, text: str) -> bool:
        if not self._ser or not self._ser.is_open:
            return False
        data = text.encode("ascii", errors="ignore")
        with self._lock:
            try:
                self._ser.write(data)
                return True
            except Exception:
                return False

    def read_available(self) -> str:
        if not self._ser or not self._ser.is_open:
            return ""
        try:
            with self._lock:
                data = self._ser.read(1024)
            return data.decode("utf-8", errors="ignore")
        except Exception:
            return ""


class MainWindow(QMainWindow):
    def __init__(self) -> None:
        super().__init__()
        self.setWindowTitle("Kartezyen Robot Kontrol (PyQt6)")
        self.client = SerialClient()

        self._build_ui()
        self._build_menu()

        # Seri okuma timer'ı
        self.timer = QTimer(self)
        self.timer.setInterval(50)  # 20 Hz
        self.timer.timeout.connect(self._poll_serial)
        self.timer.start()

        self._refresh_ports()

    def _build_menu(self) -> None:
        bar = self.menuBar()
        help_menu = bar.addMenu("Yardım")
        act = QAction("Komut Özeti", self)
        act.triggered.connect(self._show_help)
        help_menu.addAction(act)

    def _show_help(self) -> None:
        QMessageBox.information(
            self,
            "Komut Özeti",
            """
Arduino tarafı komutlar:
- 1/2/3: Eksen seç (Y/X/Z)
- d: ileri, a: geri, w: dur
- Z####: hız (µs), örn: Z0200, Z1800 (min=0150, max=4000)
- R/T: kayıt başlat/durdur
- P/Q/S: oynat/ters/durdur
- L: loop değiştir, V: bilgi
""".strip(),
        )

    def _build_ui(self) -> None:
        root = QWidget(self)
        self.setCentralWidget(root)

        # Bağlantı grubu
        grp_conn = QGroupBox("Bağlantı")
        self.cmb_ports = QComboBox()
        self.btn_refresh = QPushButton("Yenile")
        self.btn_connect = QPushButton("Bağlan")
        self.btn_disconnect = QPushButton("Kes")

        self.spn_baud = QSpinBox()
        self.spn_baud.setRange(1200, 250000)
        self.spn_baud.setSingleStep(100)
        self.spn_baud.setValue(9600)

        lay_conn = QHBoxLayout()
        lay_conn.addWidget(QLabel("Port:"))
        lay_conn.addWidget(self.cmb_ports, 1)
        lay_conn.addWidget(self.btn_refresh)
        lay_conn.addWidget(QLabel("Baud:"))
        lay_conn.addWidget(self.spn_baud)
        lay_conn.addWidget(self.btn_connect)
        lay_conn.addWidget(self.btn_disconnect)
        grp_conn.setLayout(lay_conn)

        # Eksen ve hareket grubu
        grp_axis = QGroupBox("Eksen & Hareket (Çoklu Seçim)")
        # Çoklu seçim kutuları
        self.chk_axis1 = QCheckBox("1 (Y)")
        self.chk_axis2 = QCheckBox("2 (X)")
        self.chk_axis3 = QCheckBox("3 (Z)")
        self.chk_axis_all = QCheckBox("Tümü")

        self.btn_fwd = QPushButton("İleri (d)")
        self.btn_back = QPushButton("Geri (a)")
        self.btn_stop = QPushButton("Dur (w)")

        lay_axis = QHBoxLayout()
        lay_axis.addWidget(QLabel("Eksenler:"))
        lay_axis.addWidget(self.chk_axis1)
        lay_axis.addWidget(self.chk_axis2)
        lay_axis.addWidget(self.chk_axis3)
        lay_axis.addWidget(self.chk_axis_all)
        lay_axis.addSpacing(24)
        lay_axis.addWidget(self.btn_fwd)
        lay_axis.addWidget(self.btn_back)
        lay_axis.addWidget(self.btn_stop)
        grp_axis.setLayout(lay_axis)

        # Hız grubu
        grp_speed = QGroupBox("Hız (µs)")
        self.spn_speed = QSpinBox()
        self.spn_speed.setRange(150, 4000)
        self.spn_speed.setSingleStep(10)
        self.spn_speed.setValue(200)
        self.btn_speed_send = QPushButton("Gönder (Z####)")

        lay_speed = QHBoxLayout()
        lay_speed.addWidget(QLabel("Delay:"))
        lay_speed.addWidget(self.spn_speed)
        lay_speed.addWidget(self.btn_speed_send)
        grp_speed.setLayout(lay_speed)

        # Kayıt/oynatma
        grp_play = QGroupBox("Kayıt & Oynatma")
        self.btn_rec_start = QPushButton("Kayıt Başlat (R)")
        self.btn_rec_stop = QPushButton("Kayıt Durdur (T)")
        self.btn_play = QPushButton("Oynat (P)")
        self.btn_rev = QPushButton("Ters Oynat (Q)")
        self.btn_play_stop = QPushButton("Oynatma Dur (S)")
        self.chk_loop = QCheckBox("Loop (L)")
        self.btn_info = QPushButton("Bilgi (V)")

        lay_play = QHBoxLayout()
        for w in [
            self.btn_rec_start,
            self.btn_rec_stop,
            self.btn_play,
            self.btn_rev,
            self.btn_play_stop,
            self.chk_loop,
            self.btn_info,
        ]:
            lay_play.addWidget(w)
        grp_play.setLayout(lay_play)

        # Log
        grp_log = QGroupBox("Seri Monitör")
        self.txt_log = QTextEdit()
        self.txt_log.setReadOnly(True)
        lay_log = QVBoxLayout()
        lay_log.addWidget(self.txt_log)
        grp_log.setLayout(lay_log)

        # Ana yerleşim
        main = QVBoxLayout()
        main.addWidget(grp_conn)
        main.addWidget(grp_axis)
        main.addWidget(grp_speed)
        main.addWidget(grp_play)
        main.addWidget(grp_log, 1)
        root.setLayout(main)

        # Sinyaller
        self.btn_refresh.clicked.connect(self._refresh_ports)
        self.btn_connect.clicked.connect(self._connect)
        self.btn_disconnect.clicked.connect(self._disconnect)

        # Çoklu seçim davranışları
        self.chk_axis_all.toggled.connect(self._toggle_all_axes)
        for chk in [self.chk_axis1, self.chk_axis2, self.chk_axis3]:
            chk.toggled.connect(self._sync_all_checkbox)
        # Hareketleri seçili eksenlere uygula
        self.btn_fwd.clicked.connect(lambda: self._multi_move("d"))
        self.btn_back.clicked.connect(lambda: self._multi_move("a"))
        self.btn_stop.clicked.connect(lambda: self._multi_move("w"))

        self.btn_speed_send.clicked.connect(self._send_speed)

        self.btn_rec_start.clicked.connect(lambda: self._send_text("R"))
        self.btn_rec_stop.clicked.connect(lambda: self._send_text("T"))
        self.btn_play.clicked.connect(lambda: self._send_text("P"))
        self.btn_rev.clicked.connect(lambda: self._send_text("Q"))
        self.btn_play_stop.clicked.connect(lambda: self._send_text("S"))
        self.chk_loop.toggled.connect(self._toggle_loop)
        self.btn_info.clicked.connect(lambda: self._send_text("V"))

    # ----- UI Helpers -----
    def _append_log(self, text: str) -> None:
        if not text:
            return
        self.txt_log.moveCursor(QTextCursor.MoveOperation.End)
        self.txt_log.insertPlainText(text)
        self.txt_log.moveCursor(QTextCursor.MoveOperation.End)

    def _refresh_ports(self) -> None:
        ports = self.client.list_ports()
        self.cmb_ports.clear()
        self.cmb_ports.addItems(ports)

    def _connect(self) -> None:
        port = self.cmb_ports.currentText().strip()
        baud = int(self.spn_baud.value())
        if not port:
            QMessageBox.warning(self, "Uyarı", "Lütfen bir port seçin.")
            return
        ok = self.client.open(port, baud)
        if ok:
            self._append_log(f"[PC] Bağlandı: {port} @{baud}\n")
        else:
            self._append_log("[PC] Bağlantı başarısız!\n")

    def _disconnect(self) -> None:
        self.client.close()
        self._append_log("[PC] Bağlantı kesildi.\n")

    def _send_text(self, text: str) -> None:
        if not self.client.is_open():
            QMessageBox.warning(self, "Uyarı", "Önce bağlanın.")
            return
        sent = self.client.write_text(text)
        if sent:
            pretty = text.replace("\r", "\\r").replace("\n", "\\n")
            self._append_log(f"> {pretty}\n")
        else:
            self._append_log("[PC] Gönderim hatası.\n")

    def _get_selected_axes(self) -> list[str]:
        axes: list[str] = []
        if self.chk_axis1.isChecked():
            axes.append("1")
        if self.chk_axis2.isChecked():
            axes.append("2")
        if self.chk_axis3.isChecked():
            axes.append("3")
        return axes

    def _toggle_all_axes(self, checked: bool) -> None:
        self.chk_axis1.setChecked(checked)
        self.chk_axis2.setChecked(checked)
        self.chk_axis3.setChecked(checked)

    def _sync_all_checkbox(self) -> None:
        all_on = self.chk_axis1.isChecked() and self.chk_axis2.isChecked() and self.chk_axis3.isChecked()
        self.chk_axis_all.blockSignals(True)
        self.chk_axis_all.setChecked(all_on)
        self.chk_axis_all.blockSignals(False)

    def _multi_move(self, move_cmd: str) -> None:
        axes = self._get_selected_axes()
        if not axes:
            QMessageBox.information(self, "Bilgi", "En az bir eksen seçin.")
            return
        for a in axes:
            self._send_text(a)
            self._send_text(move_cmd)

    def _send_speed(self) -> None:
        val = int(self.spn_speed.value())
        if val < 150:
            val = 150
        if val > 4000:
            val = 4000
        cmd = f"Z{val:04d}"
        self._send_text(cmd)

    def _toggle_loop(self, checked: bool) -> None:
        # Arduino tarafında L her basışta toggle ediyor.
        self._send_text("L")

    def _poll_serial(self) -> None:
        if not self.client.is_open():
            return
        data = self.client.read_available()
        if data:
            self._append_log(data)


def main() -> int:
    app = QApplication(sys.argv)
    win = MainWindow()
    win.resize(900, 600)
    win.show()
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())


