/*
 * SPDX-License-Identifier: LGPL-2.0-or-later
 *
 * Standalone MCPX scatter-gather page translation helpers.
 */

#ifndef HW_XBOX_MCPX_APU_VP_SGE_H
#define HW_XBOX_MCPX_APU_VP_SGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MCPX_SGE_PAGE_SIZE 4096u
#define MCPX_SGE_PAGE_MASK (MCPX_SGE_PAGE_SIZE - 1u)
#define MCPX_SGE_ENTRY_SIZE 8u

typedef bool (*mcpx_apu_sge_rw_fn)(void *opaque, uint32_t address,
                                    void *buffer, size_t length,
                                    bool write_to_guest);

static inline uint32_t mcpx_apu_sge_load_le32(const uint8_t bytes[4])
{
    return (uint32_t)bytes[0] |
           ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

/*
 * Copy through an SGE table whose first little-endian word in each entry is
 * the physical page base. max_sge is the highest valid entry index.
 */
static inline bool
mcpx_apu_sge_copy(void *opaque, mcpx_apu_sge_rw_fn guest_rw,
                  uint32_t sge_table_addr, uint32_t max_sge,
                  uint32_t sge_byte_offset, uint32_t guest_ram_size,
                  void *buffer, size_t length, bool write_to_guest)
{
    uint8_t *bytes = (uint8_t *)buffer;
    size_t copied = 0;

    if (!guest_rw || (!buffer && length) ||
        length > (uint64_t)UINT32_MAX + 1 - sge_byte_offset) {
        return false;
    }

    while (copied < length) {
        uint64_t logical = (uint64_t)sge_byte_offset + copied;
        uint64_t page_entry = logical / MCPX_SGE_PAGE_SIZE;
        uint32_t page_offset = (uint32_t)(logical & MCPX_SGE_PAGE_MASK);
        uint64_t descriptor =
            (uint64_t)sge_table_addr + page_entry * MCPX_SGE_ENTRY_SIZE;
        uint8_t descriptor_bytes[4];
        uint32_t page_base;
        uint64_t physical;
        size_t chunk = MCPX_SGE_PAGE_SIZE - page_offset;

        if (page_entry > max_sge ||
            descriptor + sizeof(descriptor_bytes) > guest_ram_size ||
            descriptor > UINT32_MAX ||
            !guest_rw(opaque, (uint32_t)descriptor, descriptor_bytes,
                     sizeof(descriptor_bytes), false)) {
            return false;
        }

        page_base = mcpx_apu_sge_load_le32(descriptor_bytes);
        if (page_base & MCPX_SGE_PAGE_MASK) {
            return false;
        }

        if (chunk > length - copied) {
            chunk = length - copied;
        }
        physical = (uint64_t)page_base + page_offset;
        if (physical + chunk > guest_ram_size) {
            return false;
        }

        if (!guest_rw(opaque, (uint32_t)physical, bytes + copied, chunk,
                      write_to_guest)) {
            return false;
        }
        copied += chunk;
    }

    return true;
}

#endif
