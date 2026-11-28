/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

// See MultiProcessor Specification Version 1.[14]

struct mp {             // floating pointer
  uchar signature[4];           // "_MP_"
  uint physaddr;               // phys addr of mp config table
  uchar length;                 // 1
  uchar specrev;                // [14]
  uchar checksum;               // all bytes must add up to 0
  uchar type;                   // mp system config type
  uchar imcrp;
  uchar reserved[3];
};

struct mpconf {         // configuration table header
  uchar signature[4];           // "PCMP"
  ushort length;                // total table length
  uchar version;                // [14]
  uchar checksum;               // all bytes must add up to 0
  uchar product[20];            // product id
  uint oemtable;               // oem table pointer
  ushort oemlength;             // oem table length
  ushort entry;                 // entry count
  uint lapicaddr;              // address of local apic
  ushort xlength;               // extended table length
  uchar xchecksum;              // extended table checksum
  uchar reserved;
};

struct mpproc {         // processor table entry
  uchar type;                   // entry type (0)
  uchar apicid;                 // local apic id
  uchar version;                // local apic verison
  uchar flags;                  // cpu flags
    #define MPBOOT 0x02           // this proc is the bootstrap processor
  uchar signature[4];           // cpu signature
  uint feature;                 // feature flags from cpuid instruction
  uchar reserved[8];
};

struct mpioapic {       // I/O APIC table entry
  uchar type;                   // entry type (2)
  uchar apicno;                 // I/O APIC id
  uchar version;                // I/O APIC version
  uchar flags;                  // I/O APIC flags
  uint addr;                  // I/O APIC address
};

// table entry types
#define MPPROC    0x00  // one per processor
#define MPBUS     0x01  // one per bus
#define MPIOAPIC  0x02  // One per I/O APIC
#define MPIOINTR  0x03  // one per bus interrupt source
#define MPLINTR   0x04  // one per system interrupt source

//PAGEBREAK!
// blank page
