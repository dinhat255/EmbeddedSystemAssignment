# Data in this project

`uid.csv` contains the preserved Wokwi test card (`11 22 33 44`, `Nguyen Minh Nhat`) and
eight fictitious demo users. The daily CSV files dated January through October
2026 are generated demo attendance, except `22-10-2026.csv`, which preserves a
Wokwi test scan. Do not treat demo rows as real attendance.

Run `python Serial-Server/utils/faker.py` from the project root to recreate
missing 2026 demo users and daily files. The generator uses a fixed seed and
skips existing daily files. It is never run by the serial server. The server
creates a new daily file only when it receives a valid card read.

`statistics/stats.ipynb` reads every daily CSV, so its charts include demo
records. Remove demo CSV files before using those charts for actual attendance.
