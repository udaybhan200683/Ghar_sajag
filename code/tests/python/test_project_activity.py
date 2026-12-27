import concurrent.futures
import datetime as dt
import json
from pathlib import Path
import tempfile
import unittest

from scripts import project_activity as activity

class ProjectActivityTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(); self.addCleanup(self.tmp.cleanup)
        self.path = Path(self.tmp.name) / 'project-activity.json'
        self.zone = 'Asia/Kolkata'

    def instant(self, date, hour=12):
        return dt.datetime.fromisoformat(date).replace(hour=hour, tzinfo=dt.timezone(dt.timedelta(hours=5, minutes=30)))

    def test_same_day_dedup_and_restart_persistence(self):
        for _ in range(4): activity.register(path=self.path, now=self.instant('2026-12-19'), timezone=self.zone)
        activity.register(path=self.path, now=self.instant('2026-12-20'), timezone=self.zone)
        self.assertEqual([d.isoformat() for d in activity.dates(self.path)], ['2026-12-19','2026-12-20'])

    def test_concurrent_registration_and_rollback(self):
        dates = ['2026-12-20'] * 16 + ['2026-12-21'] * 8
        with concurrent.futures.ThreadPoolExecutor(8) as pool:
            list(pool.map(lambda d: activity.register(path=self.path, now=self.instant(d), timezone=self.zone), dates))
        activity.register(path=self.path, now=self.instant('2026-12-18'), timezone=self.zone)
        self.assertEqual([d.isoformat() for d in activity.dates(self.path)], ['2026-12-20','2026-12-21'])

    def test_inactivity_counts_registered_days_only_and_exact_boundaries(self):
        rows = ['2026-11-01'] + [(dt.date(2026,11,1)+dt.timedelta(days=i)).isoformat() for i in range(1,41)]
        self.path.write_text(json.dumps({'version':1,'timezone':self.zone,'active_dates':rows}))
        last = '2026-11-01'
        self.assertEqual(activity.inactivity(last, path=self.path, today=dt.date.fromisoformat(rows[13])), 13)
        self.assertEqual(activity.inactivity(last, path=self.path, today=dt.date.fromisoformat(rows[14])), 14)
        self.assertEqual(activity.inactivity(last, path=self.path, today=dt.date.fromisoformat(rows[39])), 39)
        self.assertEqual(activity.inactivity(last, path=self.path, today=dt.date.fromisoformat(rows[40])), 40)

    def test_corrupted_unknown_history_and_no_invented_days(self):
        self.path.write_text('{bad')
        self.assertEqual(activity.dates(self.path), [])
        self.assertIsNone(activity.inactivity('2020-01-01', path=self.path))
        activity.register(path=self.path, now=self.instant('2026-12-22'), timezone=self.zone)
        self.assertEqual([d.isoformat() for d in activity.dates(self.path)], ['2026-12-22'])

    def test_midnight_timezone_boundary(self):
        activity.register(path=self.path, now=dt.datetime(2026,12,21,18,31,tzinfo=dt.timezone.utc), timezone=self.zone)
        self.assertEqual(activity.dates(self.path)[0].isoformat(), '2026-12-22')

    def test_housekeeping_once_per_active_date_without_advancing_clock(self):
        today = dt.date(2026,12,22)
        self.assertFalse(activity.claim_housekeeping(path=self.path, today=today))
        activity.register(path=self.path, now=self.instant('2026-12-22'), timezone=self.zone)
        self.assertTrue(activity.claim_housekeeping(path=self.path, today=today))
        self.assertFalse(activity.claim_housekeeping(path=self.path, today=today))
        self.assertEqual([d.isoformat() for d in activity.dates(self.path)], ['2026-12-22'])

if __name__ == '__main__': unittest.main()
