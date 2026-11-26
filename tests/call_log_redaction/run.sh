#!/bin/sh
exec "$(dirname "$0")/../run_policy_test.sh" call_log_redaction CallLogRedactionPolicyTest.cpp
