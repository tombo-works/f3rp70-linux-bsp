# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 Tombo Works
#
# In-tree build ordering mirrors the 3-tier unidirectional domain hierarchy:
#   Level 1 (physical HW) -> Level 2 (core M3) -> Level 3 (upper servers)

# Level 1
obj-$(CONFIG_F3RP70_SYSHW)	+= f3rp70-syshw/
obj-$(CONFIG_F3RP70_SRAM)	+= f3rp70-sram/
obj-$(CONFIG_F3RP70_RTC)	+= f3rp70-rtc/
obj-$(CONFIG_F3RP70_BUS)	+= f3rp70-bus/

# Level 2
obj-$(CONFIG_F3RP70_M3SYSCTL)	+= f3rp70-m3sysctl/
obj-$(CONFIG_F3RP70_M3IO)	+= f3rp70-m3io/
obj-$(CONFIG_F3RP70_M3CPU)	+= f3rp70-m3cpu/
obj-$(CONFIG_F3RP70_M3RAS)	+= f3rp70-m3ras/
obj-$(CONFIG_F3RP70_M3DEV)	+= f3rp70-m3dev/
obj-$(CONFIG_F3RP70_M3WDT)	+= f3rp70-m3wdt/

# Level 3
obj-$(CONFIG_F3RP70_M3MCOM)	+= f3rp70-m3mcom/
obj-$(CONFIG_F3RP70_M3FLNET)	+= f3rp70-m3flnet/

# Optional standalone diagnostic driver
obj-$(CONFIG_F3RP70_PHY_DUMP)	+= f3rp70-phy-dump/
