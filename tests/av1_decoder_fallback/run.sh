#!/bin/sh
exec "$(dirname "$0")/../run_policy_test.sh" av1_decoder_fallback Av1DecoderFallbackPolicyTest.cpp
