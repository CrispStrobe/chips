// SPDX-License-Identifier: MPL-2.0
export const CPC_DISK_LIMIT = 80 * 2 * 12 * 512

export function checkCpcDisk(bytes) {
  if (!(bytes instanceof Uint8Array) || bytes.length <= 256 || bytes.length > CPC_DISK_LIMIT)
    throw Error('Choose a CPC DSK of 257–' + CPC_DISK_LIMIT + ' bytes')
}

// The host owns the lifetime of the existing CPC WASM session.
export function createCpcDrive(core, handle) {
  let title
  function saveDisk() {
    const size = core._bw_cpc_copy_disc(handle, 0, 0)
    if (size < 0) throw Error('Wait for the CPC drive transfer to finish')
    if (!size) throw Error('Mount a disk in drive A first')
    const pointer = core._malloc(size)
    if (!pointer) throw Error('Disk export allocation failed')
    try {
      if (core._bw_cpc_copy_disc(handle, pointer, size) !== size) throw Error('Disk changed during export')
      return core.HEAPU8.slice(pointer, pointer + size)
    } finally { core._free(pointer) }
  }
  return {
    mountDisk(bytes, filename = 'DSK') {
      checkCpcDisk(bytes)
      const pointer = core._malloc(bytes.length)
      if (!pointer) throw Error('Disk allocation failed')
      try {
        core.HEAPU8.set(bytes, pointer)
        if (!core._bw_cpc_insert_disc(handle, pointer, bytes.length)) throw Error('CPC rejected the disk image')
        title = filename || 'DSK'
      } finally { core._free(pointer) }
    },
    ejectDisk() {
      core._bw_cpc_remove_disc(handle)
      title = undefined
    },
    saveDisk,
    catalog() {
      return title === undefined ? undefined : {title, writable: true}
    },
    snapshot() {
      return title === undefined ? undefined : {bytes: saveDisk(), title, writable: true}
    }
  }
}
