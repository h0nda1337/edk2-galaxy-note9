# SPDX-License-Identifier: BSD-2-Clause-Patent
# Deliberately no BSP binaries, persistent storage, USB or display MMIO.
APRIORI DXE {
  INF MdeModulePkg/Universal/PCD/Dxe/Pcd.inf
  INF Platform/Samsung/sdm845/crownqltechn/CrownGopDxe.inf
  INF Platform/Samsung/sdm845/crownqltechn/CrownCheckDxe.inf
}
INF MdeModulePkg/Core/Dxe/DxeMain.inf
INF Platform/Samsung/sdm845/crownqltechn/CrownProbe.inf
INF MdeModulePkg/Universal/PCD/Dxe/Pcd.inf
INF Platform/Samsung/sdm845/crownqltechn/CrownGopDxe.inf
INF Platform/Samsung/sdm845/crownqltechn/CrownCheckDxe.inf
