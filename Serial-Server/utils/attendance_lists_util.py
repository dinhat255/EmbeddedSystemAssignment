import time
import pandas as pd
import os

DIR_AL: str = "../Database/attendance_lists"


def current_date() -> str:
    """Local date of the swipe, e.g. 06-12-2026 (one attendance file per day)."""
    return time.strftime("%d-%m-%Y", time.localtime())


def attendance_list_path() -> str:
    # Computed on every swipe so a server left running past midnight starts a new file.
    return f"{DIR_AL}/{current_date()}.csv"


print(current_date())


def create_attendance_list() -> str:
    path = attendance_list_path()
    if not os.path.exists(path):
        field_names = ["card_uid", "user_name", "user_id", "last_log_date", "total_reads"]
        df = pd.DataFrame(columns=field_names)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        df.to_csv(path, index=False)
        print(f"List created: {os.path.basename(path)}")
    return path


def update_attendance_list(card_uid_str: str, user_name: str, user_id: str, path: str = None):
    if path is None:
        path = create_attendance_list()
    df = pd.read_csv(path, sep=",", engine="python")
    df = df.dropna(how="all")

    new_time = time.strftime("%d.%m.%Y %H:%M", time.localtime())

    if card_uid_str not in df["card_uid"].values:
        new_row = pd.DataFrame([{
            "card_uid": card_uid_str,
            "user_name": f"{user_name}",
            "user_id": f"{user_id}",
            "last_log_date": new_time,
            "total_reads": 0
        }])
        df = pd.concat([df, new_row], ignore_index=True)

    df.loc[df["card_uid"] == card_uid_str, "total_reads"] += 1
    df.loc[df["card_uid"] == card_uid_str, "last_log_date"] = new_time
    df.to_csv(path, index=False)

    print(f"Attendance Logged, User: '{user_name}' Time: '{new_time}'", )
