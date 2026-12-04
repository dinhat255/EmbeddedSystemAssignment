"""Create reproducible 2026 demo records without modifying existing attendance logs.

Run from any directory with ``python Serial-Server/utils/faker.py``. The serial
server never imports this module. Existing UID rows and daily CSV files are kept.
"""

import csv
import random
from datetime import date
from pathlib import Path


DATABASE = Path(__file__).resolve().parents[2] / "Database"
UID_FILE = DATABASE / "uid.csv"
ATTENDANCE_DIR = DATABASE / "attendance_lists"
DEMO_YEAR = 2026
SEED = 2026
# Vietnamese three-word names without diacritics (the LCD has no Vietnamese
# glyphs), at most 16 characters so they fit one LCD line, and no '-' (the
# firmware splits "name-id" at the first '-').
DEMO_NAMES = (
    "Tran Minh Anh", "Le Quoc Bao", "Pham Gia Han", "Hoang Duc Huy",
    "Vo Thao Linh", "Dang Hoang Nam", "Bui Phuong Nhi", "Do Tuan Kiet",
)
UID_FIELDS = ("card_uid", "user_name", "user_id")
ATTENDANCE_FIELDS = (*UID_FIELDS, "last_log_date", "total_reads")


def read_users():
    if not UID_FILE.exists():
        return []
    with UID_FILE.open(newline="", encoding="utf-8") as file:
        return list(csv.DictReader(file))


def new_student_id(rng, existing_ids):
    """Return an unused student ID of the form 2319xxx."""
    while True:
        student_id = str(rng.randrange(2_319_000, 2_320_000))
        if student_id not in existing_ids:
            existing_ids.add(student_id)
            return student_id


def create_demo_users(rng):
    users = read_users()
    existing_names = {user["user_name"] for user in users}
    existing_uids = {user["card_uid"] for user in users}
    existing_ids = {user["user_id"] for user in users}
    demo_users = []

    for name in DEMO_NAMES:
        if name in existing_names:
            demo_users.append(next(user for user in users if user["user_name"] == name))
            continue
        while True:
            uid = " ".join(f"{rng.randrange(256):02X}" for _ in range(4))
            if uid not in existing_uids:
                break
        existing_uids.add(uid)
        user = {
            "card_uid": uid,
            "user_name": name,
            "user_id": new_student_id(rng, existing_ids),
        }
        users.append(user)
        demo_users.append(user)

    DATABASE.mkdir(parents=True, exist_ok=True)
    with UID_FILE.open("w", newline="", encoding="utf-8") as file:
        writer = csv.DictWriter(file, fieldnames=UID_FIELDS)
        writer.writeheader()
        writer.writerows(users)
    return demo_users


def create_demo_attendance(demo_users):
    ATTENDANCE_DIR.mkdir(parents=True, exist_ok=True)
    created = []
    for month in range(1, 11):
        rng = random.Random(SEED + month)
        day = date(DEMO_YEAR, month, rng.randint(2, 25))
        path = ATTENDANCE_DIR / f"{day:%d-%m-%Y}.csv"
        if path.exists():
            continue
        selected = rng.sample(demo_users, rng.randint(3, len(demo_users)))
        with path.open("w", newline="", encoding="utf-8") as file:
            writer = csv.DictWriter(file, fieldnames=ATTENDANCE_FIELDS)
            writer.writeheader()
            for user in selected:
                writer.writerow({
                    **user,
                    "last_log_date": f"{day:%d.%m.%Y} {rng.randint(8, 17):02d}:{rng.randrange(60):02d}",
                    "total_reads": rng.randint(1, 4),
                })
        created.append(path.name)
    return created


if __name__ == "__main__":
    demo_users = create_demo_users(random.Random(SEED))
    created = create_demo_attendance(demo_users)
    print(f"2026 demo users: {len(demo_users)}; new attendance files: {len(created)}")
