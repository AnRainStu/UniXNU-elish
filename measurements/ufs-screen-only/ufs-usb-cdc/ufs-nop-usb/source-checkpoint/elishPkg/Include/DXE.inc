  INF MdeModulePkg/Core/Dxe/DxeMain.inf
  INF MdeModulePkg/Universal/PCD/Dxe/Pcd.inf
  INF ArmPkg/Drivers/CpuDxe/CpuDxe.inf
  INF MdeModulePkg/Core/RuntimeDxe/RuntimeDxe.inf
  INF MdeModulePkg/Universal/SecurityStubDxe/SecurityStubDxe.inf

  INF Binaries/elish/QcomPkg/Drivers/TzDxe/ScmDxeLA.inf
  INF Binaries/elish/QcomPkg/Drivers/TzDxe/TzDxeLA.inf

  INF MdeModulePkg/Universal/WatchdogTimerDxe/WatchdogTimer.inf
  INF MdeModulePkg/Universal/CapsuleRuntimeDxe/CapsuleRuntimeDxe.inf
  INF MdeModulePkg/Universal/ReportStatusCodeRouter/RuntimeDxe/ReportStatusCodeRouterRuntimeDxe.inf
  INF MdeModulePkg/Universal/StatusCodeHandler/RuntimeDxe/StatusCodeHandlerRuntimeDxe.inf
  INF MdeModulePkg/Universal/Variable/RuntimeDxe/VariableRuntimeDxe.inf
  INF EmbeddedPkg/EmbeddedMonotonicCounter/EmbeddedMonotonicCounter.inf
  INF EmbeddedPkg/SimpleTextInOutSerial/SimpleTextInOutSerial.inf
  INF MdeModulePkg/Universal/ResetSystemRuntimeDxe/ResetSystemRuntimeDxe.inf
  INF EmbeddedPkg/RealTimeClockRuntimeDxe/RealTimeClockRuntimeDxe.inf
  INF EmbeddedPkg/MetronomeDxe/MetronomeDxe.inf
  INF MdeModulePkg/Universal/PrintDxe/PrintDxe.inf
  INF MdeModulePkg/Universal/DevicePathDxe/DevicePathDxe.inf
  INF MdeModulePkg/Universal/Console/ConPlatformDxe/ConPlatformDxe.inf
  INF MdeModulePkg/Universal/Console/ConSplitterDxe/ConSplitterDxe.inf
  INF MdeModulePkg/Universal/Console/GraphicsConsoleDxe/GraphicsConsoleDxe.inf
  INF MdeModulePkg/Universal/HiiDatabaseDxe/HiiDatabaseDxe.inf

  INF Binaries/elish/QcomPkg/Drivers/EnvDxe/EnvDxe.inf

  INF ArmPkg/Drivers/ArmGicDxe/ArmGicDxe.inf
  INF ArmPkg/Drivers/TimerDxe/TimerDxe.inf

  INF Binaries/elish/QcomPkg/Drivers/ChipInfoDxe/ChipInfoDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/SmemDxe/SmemDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/ULogDxe/ULogDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/NpaDxe/NpaDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/CmdDbDxe/CmdDbDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/PwrUtilsDxe/PwrUtilsDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/RpmhDxe/RpmhDxe.inf
!if $(USE_CUSTOM_DISPLAY_DRIVER) == 1
	INF Binaries/elish/QcomPkg/Drivers/CPRDxe/CPRDxe.inf
!endif
  INF Binaries/elish/QcomPkg/Drivers/PdcDxe/PdcDxe.inf

  INF Binaries/elish/MdeModulePkg/Universal/Disk/DiskIoDxe/DiskIoDxe.inf
  INF Binaries/elish/MdeModulePkg/Universal/Disk/PartitionDxe/PartitionDxe.inf
  INF FatPkg/EnhancedFatDxe/Fat.inf
  INF MdeModulePkg/Universal/Disk/UnicodeCollation/EnglishDxe/EnglishDxe.inf

  # The boot image's ramdisk (the UniXNU payload volume) as a read-only block
  # device. The driver takes every range from the device tree the previous
  # stage hands over, so the shengPkg driver serves this board unchanged.
  INF UniXNUPkg/Driver/UniXNURamDiskDxe/UniXNURamDiskDxe.inf
  # The XNU loader is part of the firmware: a driver loaded from a volume is
  # refused by the image verification of this build.
  INF DarwinBootPkg/Driver/DarwinBoot.inf

  INF Binaries/elish/QcomPkg/Drivers/DALSYSDxe/DALSYSDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/ClockDxe/ClockDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/VcsDxe/VcsDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/HALIOMMUDxe/HALIOMMUDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/HWIODxe/HWIODxe.inf
  INF Binaries/elish/QcomPkg/Drivers/GpiDxe/GpiDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/I2CDxe/I2CDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/SPIDxe/SPIDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/SPMIDxe/SPMIDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/SdccDxe/SdccDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/UFSDxe/UFSDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/TLMMDxe/TLMMDxe.inf

!if $(USE_CUSTOM_DISPLAY_DRIVER) == 1
	INF Binaries/elish/QcomPkg/Drivers/DisplayDxe/DisplayDxe.inf
!else
	INF SiliciumPkg/Drivers/SimpleFbDxe/SimpleFbDxe.inf
!endif

  INF Binaries/elish/QcomPkg/Drivers/PlatformInfoDxe/PlatformInfoDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/ButtonsDxe/ButtonsDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/PmicDxe/PmicDxeLa.inf
  INF Binaries/elish/QcomPkg/Drivers/ChargerExDxe/ChargerExDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/QcomChargerDxe/QcomChargerDxeLA.inf
  INF Binaries/elish/QcomPkg/Drivers/UsbPwrCtrlDxe/UsbPwrCtrlDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/AdcDxe/AdcDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/TsensDxe/TsensDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/LimitsDxe/LimitsDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/DDRInfoDxe/DDRInfoDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/UsbfnDwc3Dxe/UsbfnDwc3Dxe.inf
  INF Binaries/elish/QcomPkg/Drivers/XhciPciEmulationDxe/XhciPciEmulationDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/XhciDxe/XhciDxe.inf

  INF MdeModulePkg/Bus/Usb/UsbBusDxe/UsbBusDxe.inf
  INF MdeModulePkg/Bus/Usb/UsbKbDxe/UsbKbDxe.inf
  INF MdeModulePkg/Bus/Usb/UsbMassStorageDxe/UsbMassStorageDxe.inf

  INF Binaries/elish/QcomPkg/Drivers/UsbMsdDxe/UsbMsdDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/UsbDeviceDxe/UsbDeviceDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/UsbConfigDxe/UsbConfigDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/UsbInitDxe/UsbInitDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/HashDxe/HashDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/CipherDxe/CipherDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/MacDxe/MacDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/RNGDxe/RngDxe.inf

  INF MdeModulePkg/Universal/BdsDxe/BdsDxe.inf

  INF Binaries/elish/QcomPkg/Drivers/SPSSDxe/SPSSDxe.inf
  INF Binaries/elish/QcomPkg/Drivers/ShmBridgeDxe/ShmBridgeDxeLA.inf
