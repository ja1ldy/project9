# SPDX-License-Identifier: ISC
.PHONY: release-sets check-sets
release-sets: all stage-xbase
	$(PYTHON) tools/mksets.py $(BUILD)/root-xbase $(BUILD)/kernel.elf $(BUILD)/kernel.bin $(BUILD)/boot.bin usr/x11/vendor/tinyx/fonts/sources $(BUILD)/sets
check-sets:
	$(PYTHON) tests/sets.py
check: check-sets
