/* Device and section name lookups. */
#include "device.h"
#include <string.h>

const char *elektron_device_name(uint8_t id) {
    switch (id) {
        case DEV_SIDSTATION: return "SidStation";
        case DEV_MACHINEDRUM: return "Machinedrum";
        case DEV_MONOMACHINE: return "Monomachine";
        case DEV_TM1: return "TM-1";
        case DEV_OCTATRACK: return "Octatrack";
        case DEV_ANALOG_FOUR: return "Analog Four / Analog Keys";
        case DEV_ANALOG_RYTM: return "Analog Rytm";
        case DEV_ANALOG_HEAT: return "Analog Heat";
        case DEV_ANALOG_DRIVE: return "Analog Drive";
        case DEV_DIGITAKT: return "Digitakt";
        case DEV_ANALOG_FOUR_II: return "Analog Four MKII";
        case DEV_ANALOG_RYTM_II: return "Analog Rytm MKII";
        case DEV_DIGITONE: return "Digitone / Digitone Keys";
        case DEV_ANALOG_HEAT_II: return "Analog Heat MKII";
        case DEV_MODEL_SAMPLES: return "Model:Samples";
        case DEV_MODEL_CYCLES: return "Model:Cycles";
        case DEV_ANALOG_HEAT_FX: return "Analog Heat +FX";
        case DEV_DIGITAKT_II: return "Digitakt II";
        case DEV_DIGITONE_II: return "Digitone II";
        case DEV_SYNTAKT: return "Syntakt";
        default: return "unknown";
    }
}

/* Inferred names for section reports and extracted filenames. */
const char *elektron_section_name(uint32_t id) {
    switch (id) {
        case 1: return "FPGA";
        case 2: return "bootstrap";
        case 3: return "MAIN OS";
        case 4: return "updater";
        case 5: return "meta";
        case 6: return "boot";
        case 7: return "blob";
        default: return "?";
    }
}
