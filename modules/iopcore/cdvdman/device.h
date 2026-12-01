void DeviceInit(void);   // Called in _start()
void DeviceDeinit(void); // Called in _exit(). Interrupts are disabled.
int DeviceReady(void);   // Check if device is ready

void DeviceFSInit(void);  // Called when the filesystem layer is initialized
void DeviceLock(void);    // Prevents further accesses to the device.
void DeviceUnmount(void); // Called when OPL is shutting down.
void DeviceStop(void);    // Called before the PS2 is to be shut down.

int DeviceReadSectors(u64 lsn, void *buffer, unsigned int sectors);

// RIPPS2 build 108: RIPSHOT's roll on the device that launched the game (ripshot_iop.c). Bytes, whole sectors.
u32 DeviceRollBytes(void);                               // 0: this launch has no roll
int DeviceRollIo(int write, u32 offset, void *buf, u32 size); // size, or < 0
int rsIopInit(u32 ee_ack);                               // ripshot_iop.c: CDSC_RIPSHOT_INIT
