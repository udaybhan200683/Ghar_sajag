#!/usr/bin/env python3
"""Report local Engineering observation readiness without reserving authority.

This is an informational snapshot. It never opens hardware, changes policy,
consumes a receipt, or replaces the operation's admission checks.
"""
from datetime import datetime, timezone
import json

import gs117_hil_authorization as auth
import gs117_tc001_console as console


def bootstrap_summary(path, now):
    """Describe declared policy metadata separately from validated admission."""
    try:
        policy = auth._read_private_json(path)
        expiry = policy.get('expires_at')
        if expiry is None:
            expiry_status = 'NO_FIXED_EXPIRY_RECORDED'
        else:
            deadline = datetime.fromisoformat(expiry)
            expiry_status = 'EXPIRED' if deadline <= now else 'NOT_EXPIRED'
        if policy.get('revoked') is True:
            state = 'REVOKED'
        elif policy.get('active') is not True:
            state = 'INACTIVE'
        else:
            state = 'ACTIVE_DECLARATION'
        return {
            'declared_state': state,
            'expiry': expiry_status,
            'scope': ('BOOTSTRAP_ONLY' if policy.get('procedures') == ['protected_gs40_bootstrap']
                      else 'OTHER_OR_UNVERIFIED'),
            'registered_fixture': ('MATCHES_RECORD' if policy.get('identity') == auth.IDENTITY
                                   else 'MISMATCH'),
        }
    except FileNotFoundError:
        return {'declared_state': 'MISSING', 'expiry': 'UNKNOWN', 'scope': 'UNKNOWN'}
    except (OSError, ValueError, TypeError):
        return {'declared_state': 'UNREADABLE_OR_INVALID', 'expiry': 'UNKNOWN', 'scope': 'UNKNOWN'}


def validation_summary(check):
    # Permit only known public status categories; exception details may contain
    # private paths or data. The underlying validator remains authoritative.
    try:
        result = check()
        status = result.get('status')
        reason = result.get('reason')
    except (OSError, ValueError, KeyError, TypeError) as error:
        status = 'BLOCKED'
        reason = str(error) if isinstance(error, ValueError) else None
    if status in ('ACTIVE', 'SESSION_LIMIT_REACHED', 'SAFETY_LATCHED'):
        return {'validation': status, 'procedure_review': 'VALIDATED'}
    if reason in ('standing_policy_procedure_fingerprint_mismatch',
                  'development_reviewed_procedure_changed'):
        return {'validation': 'BLOCKED', 'procedure_review': 'CHANGED_REVIEW_REQUIRED'}
    if reason in ('standing_policy_inactive_expired_or_scope_mismatch',
                  'development_consent_scope_mismatch'):
        return {'validation': 'BLOCKED', 'procedure_review': 'NOT_VERIFIED',
                'reason': 'POLICY_STATE_OR_SCOPE_REJECTED'}
    if reason == 'standing_policy_failure_latched_or_limit_reached':
        return {'validation': 'BLOCKED', 'procedure_review': 'VALIDATED',
                'reason': 'FAILURE_LATCH_OR_SESSION_LIMIT'}
    return {'validation': 'BLOCKED', 'procedure_review': 'NOT_VERIFIED',
            'reason': 'CHECK_REJECTED_OR_UNAVAILABLE'}


def passive_observation_summary():
    result = {
        'operation': 'S3_ONLY_PASSIVE_OBSERVATION',
        'device_scope': 'REGISTERED_S3_COM10',
        'standing_admission': 'UNAVAILABLE_FOR_S3_ONLY',
        'receipt_issuance': 'NO_MAINTAINED_OWNER_ISSUER_IDENTIFIED',
        'supervision': 'REQUIRED_NOT_VERIFIED_BY_REPORT',
        'serial_open_reset_risk': 'PRESENT',
    }
    try:
        receipt = console.read_only_observe_approval(console.OBSERVE_APPROVAL)
        if receipt['approval_ref'] not in console.S3_PASSIVE_OBSERVATION_REFS:
            result.update(receipt='SCOPE_MISMATCH', status='BLOCKED')
        else:
            result.update(receipt='VALIDATED', status='PENDING_LIVE_GUARDS')
    except (OSError, ValueError, KeyError, TypeError) as error:
        known_reasons = {
            'one_use_read_only_observation_approval_missing_or_consumed': 'MISSING_OR_CONSUMED',
            'one_use_observation_approval_already_consumed': 'CONSUMED_REPLAY',
            'one_use_observation_approval_scope_or_identity_mismatch': 'SCOPE_OR_IDENTITY_MISMATCH',
            'one_use_observation_approval_timestamp_invalid': 'INVALID_TIMESTAMP',
        }
        result.update(receipt=known_reasons.get(str(error), 'REJECTED_OR_UNAVAILABLE'),
                      status='BLOCKED')
    result['owner_action'] = (
        'Confirm supervision and use the existing guarded observer.'
        if result['status'] == 'PENDING_LIVE_GUARDS' else
        'Obtain independent review and adult-owner authorization for a supported '
        'S3-only owner-managed workflow. The paired observer has a different scope.'
    )
    return result


def report():
    now = datetime.now(timezone.utc)
    return {
        'report_only': True,
        'hardware_access': 'NOT_ATTEMPTED',
        's3_passive_observation': passive_observation_summary(),
        'paired_engineering_observation': {
            'scope': 'REGISTERED_C3_AND_S3',
            'status': 'SEPARATE_SCOPE_LIVE_ADMISSION_NOT_CHECKED',
        },
        'legacy_hil_policy': {**bootstrap_summary(auth.POLICY, now),
                              **validation_summary(auth.status)},
        'persistent_development_policy': {**bootstrap_summary(auth.DEV_POLICY, now),
                                           **validation_summary(auth.development_status)},
    }


if __name__ == '__main__':
    print(json.dumps(report(), indent=2, sort_keys=True))
