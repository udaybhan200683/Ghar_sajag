"""Host-only regression for the informational observation status report."""
from datetime import datetime, timedelta, timezone
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools' / 'local'))
import gs117_authorization_status as status


class AuthorizationStatusTest(unittest.TestCase):
    def test_bootstrap_metadata_distinguishes_expiry_revocation_and_scope(self):
        now = datetime.now(timezone.utc)
        policy = {'active': True, 'revoked': False, 'identity': status.auth.IDENTITY,
                  'procedures': ['protected_gs40_bootstrap'],
                  'expires_at': (now - timedelta(days=1)).isoformat()}
        with patch.object(status.auth, '_read_private_json', return_value=policy):
            result = status.bootstrap_summary(status.auth.POLICY, now)
            self.assertEqual(result['expiry'], 'EXPIRED')
            self.assertEqual(result['scope'], 'BOOTSTRAP_ONLY')
            self.assertEqual(result['registered_fixture'], 'MATCHES_RECORD')
            policy.update(active=False, expires_at=None, identity={})
            result = status.bootstrap_summary(status.auth.POLICY, now)
            self.assertEqual(result['declared_state'], 'INACTIVE')
            self.assertEqual(result['registered_fixture'], 'MISMATCH')
            policy['revoked'] = True
            self.assertEqual(status.bootstrap_summary(status.auth.POLICY, now)['declared_state'], 'REVOKED')

    def test_review_and_failure_latch_are_reported_without_private_details(self):
        for code in ('standing_policy_procedure_fingerprint_mismatch',
                     'development_reviewed_procedure_changed'):
            result = status.validation_summary(lambda: {'status': 'BLOCKED', 'reason': code})
            self.assertEqual(result['procedure_review'], 'CHANGED_REVIEW_REQUIRED')
        result = status.validation_summary(lambda: {'status': 'SAFETY_LATCHED'})
        self.assertEqual(result['validation'], 'SAFETY_LATCHED')
        result = status.validation_summary(lambda: {'status': 'ACTIVE'})
        self.assertEqual(result['procedure_review'], 'VALIDATED')
        result = status.validation_summary(lambda: {'status': 'BLOCKED', 'reason': 'private-path-or-data'})
        self.assertNotIn('private-path-or-data', json.dumps(result))

    def test_receipt_failures_have_distinct_categories(self):
        for reason, expected in (
            ('one_use_read_only_observation_approval_missing_or_consumed', 'MISSING_OR_CONSUMED'),
            ('one_use_observation_approval_already_consumed', 'CONSUMED_REPLAY'),
            ('one_use_observation_approval_scope_or_identity_mismatch', 'SCOPE_OR_IDENTITY_MISMATCH'),
            ('private-receipt-data', 'REJECTED_OR_UNAVAILABLE'),
        ):
            with self.subTest(reason=reason), patch.object(
                status.console, 'read_only_observe_approval', side_effect=ValueError(reason)
            ):
                result = status.passive_observation_summary()
                self.assertEqual(result['receipt'], expected)
                self.assertEqual(result['status'], 'BLOCKED')
                self.assertEqual(result['standing_admission'], 'UNAVAILABLE_FOR_S3_ONLY')
                self.assertNotIn('private-receipt-data', json.dumps(result))

    def test_valid_receipt_is_only_pending_live_guards_and_pair_is_rejected(self):
        # Mock the validator's result; never create or consume a receipt.
        with patch.object(status.console, 'read_only_observe_approval', return_value={
            'approval_ref': status.console.S3_PASSIVE_OBSERVATION_REFS[0],
            'private_value': 'do-not-display',
        }):
            result = status.passive_observation_summary()
            self.assertEqual(result['status'], 'PENDING_LIVE_GUARDS')
            self.assertNotIn('do-not-display', json.dumps(result))
        with patch.object(status.console, 'read_only_observe_approval', return_value={
            'approval_ref': 'paired-scope',
        }):
            result = status.passive_observation_summary()
            self.assertEqual(result['receipt'], 'SCOPE_MISMATCH')
            self.assertEqual(result['status'], 'BLOCKED')

    def test_report_does_not_reserve_or_access_hardware(self):
        with patch.object(status.auth, '_read_private_json', side_effect=FileNotFoundError), \
             patch.object(status.auth, 'status', return_value={'status': 'BLOCKED'}), \
             patch.object(status.auth, 'development_status', side_effect=FileNotFoundError), \
             patch.object(status.console, 'read_only_observe_approval', side_effect=FileNotFoundError), \
             patch.object(status.console, 'powershell') as powershell, \
             patch.object(status.auth, 'engineering_functional_session') as reserve:
            result = status.report()
            self.assertTrue(result['report_only'])
            self.assertEqual(result['hardware_access'], 'NOT_ATTEMPTED')
            self.assertEqual(result['legacy_hil_policy']['declared_state'], 'MISSING')
            powershell.assert_not_called()
            reserve.assert_not_called()


if __name__ == '__main__':
    unittest.main()
