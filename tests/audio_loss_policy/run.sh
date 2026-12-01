#!/bin/sh
exec "$(dirname "$0")/../run_policy_test.sh" audio_loss_policy AudioLossPolicyTest.cpp
