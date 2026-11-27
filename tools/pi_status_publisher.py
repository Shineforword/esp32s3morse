#!/usr/bin/env python3
"""香橙派状态发布：定时把系统状态通过 MQTT 发给 ESP32 表盘。

用法：
    python3 tools/pi_status_publisher.py           # 每 10 秒
    python3 tools/pi_status_publisher.py 5         # 每 5 秒
    STATUS_TOPIC=esp32/status MQTT_HOST=192.168.101.73 python3 tools/pi_status_publisher.py

依赖：本机已安装 mosquitto_pub（Mosquitto 客户端）；broker 默认 127.0.0.1:1883。
消息格式：{"text": "10:25:03 45.2C L0.80 M42%"}
也可发纯文本，固件同样会显示。
"""

import json
import os
import subprocess
import sys
import time

TOPIC = os.environ.get("STATUS_TOPIC", "esp32/status")
BROKER = os.environ.get("MQTT_HOST", "127.0.0.1")
INTERVAL = float(sys.argv[1]) if len(sys.argv) > 1 else 10.0


def cpu_temp_c():
    try:
        with open("/sys/class/thermal/thermal_zone0/temp") as f:
            return float(f.read().strip()) / 1000.0
    except Exception:
        return None


def mem_used_pct():
    try:
        info = {}
        with open("/proc/meminfo") as f:
            for line in f:
                key, val = line.split(":", 1)
                info[key] = int(val.split()[0])
        total = info.get("MemTotal", 0)
        avail = info.get("MemAvailable", 0)
        return 100.0 * (total - avail) / total if total else None
    except Exception:
        return None


def build_text():
    parts = [time.strftime("%H:%M:%S")]
    temp = cpu_temp_c()
    if temp is not None:
        parts.append("%.1fC" % temp)
    try:
        parts.append("L%.2f" % os.getloadavg()[0])
    except Exception:
        pass
    mem = mem_used_pct()
    if mem is not None:
        parts.append("M%.0f%%" % mem)
    return " ".join(parts)


def main():
    print("publishing to %s topic %s every %ss" % (BROKER, TOPIC, INTERVAL), flush=True)
    while True:
        payload = json.dumps({"text": build_text()}, ensure_ascii=False)
        subprocess.run(
            ["mosquitto_pub", "-h", BROKER, "-t", TOPIC, "-m", payload],
            check=False,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        time.sleep(INTERVAL)


if __name__ == "__main__":
    main()
