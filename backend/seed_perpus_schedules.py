"""Seed Perpus 1 and Perpus 2 schedules into the smart classroom database."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from database import SessionLocal, init_db
from models import ClassSchedule

PERPUS_SCHEDULES = [
    {
        "kelas": "TMJ 1A",
        "day": "Senin",
        "slot": "5 - 8",
        "start_time": "10:50",
        "end_time": "15:00",
        "subject": "Pendidikan Agama",
        "lecturer": "Melisa",
        "room": "Perpus 1",
        "sks": 2,
    },
    {
        "kelas": "RKS 1A",
        "day": "Selasa",
        "slot": "1 - 6",
        "start_time": "07:30",
        "end_time": "13:20",
        "subject": "Fisika Dasar",
        "lecturer": "Dr. Prihatin",
        "room": "Perpus 1",
        "sks": 3,
    },
    {
        "kelas": "RKS 1A",
        "day": "Selasa",
        "slot": "7 - 12",
        "start_time": "13:20",
        "end_time": "18:55",
        "subject": "Jaringan Komputer",
        "lecturer": "Fachroni Arbi",
        "room": "Perpus 1",
        "sks": 3,
    },
    {
        "kelas": "TMJ 3A",
        "day": "Rabu",
        "slot": "5 - 8",
        "start_time": "10:50",
        "end_time": "15:00",
        "subject": "English for IT Professional",
        "lecturer": "Ratna Widya",
        "room": "Perpus 1",
        "sks": 2,
    },
    {
        "kelas": "TMJ 1C",
        "day": "Kamis",
        "slot": "1 - 4",
        "start_time": "07:30",
        "end_time": "10:50",
        "subject": "Pendidikan Agama",
        "lecturer": "Hidayat",
        "room": "Perpus 1",
        "sks": 2,
    },
    {
        "kelas": "TMJ 3B",
        "day": "Jumat",
        "slot": "1 - 4",
        "start_time": "07:30",
        "end_time": "10:50",
        "subject": "Infrastruktur Jaringan/ perutean dan penyambungan",
        "lecturer": "Iik Muhamad",
        "room": "Perpus 1",
        "sks": 2,
    },
    {
        "kelas": "TMJ 3B",
        "day": "Jumat",
        "slot": "5 - 8",
        "start_time": "10:50",
        "end_time": "16:05",
        "subject": "Organisasi & Arsitektur Komputer",
        "lecturer": "Budiarto",
        "room": "Perpus 1",
        "sks": 2,
    },

    {
        "kelas": "TMJ-CCIT 3A",
        "day": "Senin",
        "slot": "1 - 4",
        "start_time": "07:30",
        "end_time": "10:50",
        "subject": "Metode Numerik",
        "lecturer": "Ayu Rosyida",
        "room": "Perpus 2",
        "sks": 2,
    },
    {
        "kelas": "TMJ-CCIT 3A",
        "day": "Senin",
        "slot": "5 - 8",
        "start_time": "10:50",
        "end_time": "15:00",
        "subject": "English for IT Professional",
        "lecturer": "Ratna Widya",
        "room": "Perpus 2",
        "sks": 2,
    },
    {
        "kelas": "TMJ 5B",
        "day": "Rabu",
        "slot": "1 - 6",
        "start_time": "07:30",
        "end_time": "13:20",
        "subject": "Perencanaan Jaringan",
        "lecturer": "Asep Kurniawan",
        "room": "Perpus 2",
        "sks": 3,
    },
    {
        "kelas": "TMJ 5B",
        "day": "Rabu",
        "slot": "7 - 12",
        "start_time": "13:20",
        "end_time": "18:55",
        "subject": "Implementasi Jaringan",
        "lecturer": "Dwi Ermawati / Chandra Wirawan",
        "room": "Perpus 2",
        "sks": 3,
    },
    {
        "kelas": "TMJ 3C",
        "day": "Kamis",
        "slot": "1 - 4",
        "start_time": "07:30",
        "end_time": "10:50",
        "subject": "Organisasi & Arsitektur Komputer",
        "lecturer": "Fachroni Arbi",
        "room": "Perpus 2",
        "sks": 2,
    },
    {
        "kelas": "TMJ 3C",
        "day": "Kamis",
        "slot": "5 - 8",
        "start_time": "10:50",
        "end_time": "15:00",
        "subject": "Rekayasa Perangkat Lunak",
        "lecturer": "Maria Agustin",
        "room": "Perpus 2",
        "sks": 2,
    },
    {
        "kelas": "TMJ-CCIT 5A",
        "day": "Jumat",
        "slot": "1 - 6",
        "start_time": "07:30",
        "end_time": "13:20",
        "subject": "Perencanaan Jaringan",
        "lecturer": "Asep Kurniawan",
        "room": "Perpus 2",
        "sks": 3,
    },
    {
        "kelas": "TMJ-CCIT 5A",
        "day": "Jumat",
        "slot": "7 - 12",
        "start_time": "14:10",
        "end_time": "19:45",
        "subject": "Pemodelan Jaringan",
        "lecturer": "Iik Muhamad",
        "room": "Perpus 2",
        "sks": 3,
    },
]

def seed(clear_existing: bool = True):
    init_db()
    db = SessionLocal()
    try:
        if clear_existing:
            db.query(ClassSchedule).delete()
            db.commit()
            print("Existing schedules cleared.")

        count = 0
        for item in PERPUS_SCHEDULES:
            sched = ClassSchedule(
                kelas=item["kelas"],
                day=item["day"],
                slot=item["slot"],
                start_time=item["start_time"],
                end_time=item["end_time"],
                subject=item["subject"],
                lecturer=item["lecturer"],
                room=item["room"],
                sks=item["sks"],
            )
            db.add(sched)
            count += 1

        db.commit()
        print(f"Successfully seeded {count} Perpus 1 & Perpus 2 schedule slots into database.")
    finally:
        db.close()

if __name__ == "__main__":
    seed()
