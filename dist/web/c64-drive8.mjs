// SPDX-License-Identifier: MPL-2.0
import {copyD64, createD64, openD64, dataOutputRequest} from './d64.mjs'
export {D64_LIMIT} from './d64.mjs'

// A C64 session owns this service for as long as it owns the WASM handle.
// The host calls servicePending() after executing a slice.
export function createC64Drive8(core, handle) {
  let c64Disk, writable, readOnlyImage, lastLoad, lastSave, lastOpen, lastDos
  const outputRequests = new Map()
  function outputNameInUse(name) {
    for (const [logical, {name: openName}] of outputRequests) {
      if (!core._bw_c64_writer_open(handle, logical)) outputRequests.delete(logical)
      else if (openName.length === name.length && openName.every((byte, i) => byte === name[i])) return true
    }
    return false
  }
  function withMedia(parts, apply) {
    const bytes = parts[0]
    if (!bytes?.length) return apply(0, 0)
    const pointer = core._malloc(bytes.length)
    if (!pointer) throw Error('Emulator allocation failed')
    try {
      core.HEAPU8.set(bytes, pointer)
      return apply(pointer, bytes.length)
    } finally { core._free(pointer) }
  }
  const dosMessages = {
    0: 'OK', 1: 'FILES SCRATCHED', 23: 'READ ERROR', 25: 'WRITE ERROR', 26: 'WRITE PROTECT ON',
    30: 'SYNTAX ERROR', 60: 'WRITE FILE OPEN', 62: 'FILE NOT FOUND',
    63: 'FILE EXISTS', 64: 'FILE TYPE MISMATCH', 66: 'ILLEGAL TRACK OR SECTOR', 70: 'NO CHANNEL',
    72: 'DISK FULL', 73: 'CRISPEMU DRIVE', 74: 'DRIVE NOT READY'
  }
  function dosStatus(code, track = 0, sector = 0) {
    const bytes = new TextEncoder().encode(String(code).padStart(2, '0') + ',' + dosMessages[code] + ',' +
      String(track).padStart(2, '0') + ',' + String(sector).padStart(2, '0') + '\r')
    withMedia([bytes], (ptr, size) => core._bw_c64_dos_status(handle, ptr, size))
  }
  function dosCommand(command) {
    let code = 30, track = 0, sector = 0, operation
    const text = command.trim()
    const rename = /^R(?:ENAME)?0?:([^=]+)=([^=]+)$/.exec(text)
    const copy = /^C(?:OPY)?0?:([^=,:]+)=((?:0:)?[^=,:]+(?:,(?:0:)?[^=,:]+){0,3})$/.exec(text)
    const scratch = /^S(?:CRATCH)?0?:([^,:]+(?:,(?:0:)?[^,:]+)*)$/.exec(text)
    const validate = /^V(?:ALIDATE)?0?$/.test(text)
    const blockRead = /^U1 *:? *(\d{1,2})[ ,]+(\d)[ ,]+(\d{1,2})[ ,]+(\d{1,2})$/.exec(text)
    const seek = /^B-P *:? *(\d{1,2})[ ,]+(\d{1,3})$/.exec(text)
    const format = /^N(?:EW)?0?:([^,:]+)(?:,([^,:]+))?$/.exec(text)
    if (blockRead) {
      const [, channel, drive, diskTrack, diskSector] = blockRead.map(Number)
      if (drive !== 0) code = 74
      else {
        try {
          const block = c64Disk.readSector(diskTrack, diskSector)
          code = withMedia([block], pointer => core._bw_c64_buffer(handle, channel, pointer, 0))
        } catch (error) {
          code = /Invalid D64 sector/.test(error.message) ? 66 : 23
          track = diskTrack
          sector = diskSector
        }
      }
    } else if (seek) {
      code = core._bw_c64_buffer(handle, Number(seek[1]), 0, Number(seek[2]))
    } else if (/^(?:I(?:NITIALIZE)?0?|UJ)$/.test(text)) {
      core._bw_c64_dos_data_files(handle, 1)
      outputRequests.clear()
      code = text === 'UJ' ? 73 : 0
    } else if (rename || copy || scratch || format || validate) {
      if (!writable) code = 26
      else if (core._bw_c64_dos_data_files(handle, 0)) code = 60
      else {
        const nameBytes = value => Uint8Array.from(value, char => char.charCodeAt(0))
        const names = value => value.split(',').map(name => nameBytes(name.replace(/^0:/, '')))
        try {
          if (rename || copy) {
            const [, to, from] = rename || copy
            code = rename ? writable.renameFile(nameBytes(from), nameBytes(to)) :
              writable.copyFiles(names(from), nameBytes(to))
            if (code === 0) operation = {filename: to, type: rename ? 'RENAME' : 'COPY'}
          } else if (scratch) {
            track = writable.scratchFiles(...names(scratch[1]))
            code = 1
            if (track) operation = {filename: scratch[1], type: 'SCRATCH'}
          } else if (validate) {
            const reclaimed = writable.reclaimUnusedBlocks()
            code = 0
            if (reclaimed) operation = {filename: c64Disk.title, type: 'VALIDATE', blocks: reclaimed}
          } else {
            if (format[2] === undefined) writable.clearDirectory(format[1])
            else writable = createD64(format[1], format[2])
            code = 0
            operation = {filename: format[1], type: 'FORMAT'}
          }
        } catch (error) {
          code = /disk is full|directory is full/.test(error.message) ? 72 : 30
        }
      }
    }
    if (operation) {
      c64Disk = openD64(writable.snapshot())
      lastSave = {...operation, sequence: (lastSave?.sequence ?? 0) + 1}
    }
    dosStatus(code, track, sector)
    lastDos = {command, code, message: dosMessages[code],
      ...(track ? {track} : {}), ...(sector ? {sector} : {})}
    return Boolean(operation)
  }
  function finishDosWrite() {
    try {
      const length = core._bw_c64_dos_size(handle)
      const ptr = core._bw_c64_dos_command(handle) >>> 0
      return dosCommand(length < 0 ? '' : String.fromCharCode(...core.HEAPU8.subarray(ptr, ptr + length)))
    } finally { core._bw_c64_dos_done(handle) }
  }
  const peek = addr => core._bw_mem_read(handle, addr)
  function driveFilename() {
    // SETNAM's documented C64 KERNAL workspace.
    const length = peek(0xb7)
    const nameAddress = peek(0xbb) | (peek(0xbc) << 8)
    return Uint8Array.from({length}, (_, i) => peek((nameAddress + i) & 65535))
  }
  function finishDriveLoad() {
    const verify = core._bw_cpu_reg(handle, 3) === 1
    const name = driveFilename()
    const filename = String.fromCharCode(...name)
    const pattern = filename.startsWith('0:') ? name.subarray(2) : name
    const requestedAddress = core._bw_cpu_reg(handle, 4) | core._bw_cpu_reg(handle, 5) << 8
    let failure = 23
    try {
      if (!pattern.length) {
        dosStatus(30)
        core._bw_c64_load_result(handle, 0, 0, 0, 8)
        lastLoad = {filename, error: 'Missing filename'}
        return
      }
      const directory = filename.startsWith('$')
      const entry = directory ? undefined : c64Disk.findPrg(pattern)
      if (!directory && entry === undefined) {
        failure = 62
        throw Error('File not found')
      }
      const relocated = peek(0xb9) === 0
      const program = directory
        ? c64Disk.directoryPrg(relocated ? requestedAddress : 0x0801, filename)
        : c64Disk.readPrg(entry)
      const address = relocated ? requestedAddress : program[0] | program[1] << 8
      const payload = program.subarray(2)
      const result = withMedia([payload], (ptr, size) => core._bw_c64_load_result(handle, ptr, size, address, 0))
      if (!result)
        throw Error('Program exceeds C64 memory')
      lastLoad = {filename, address, bytes: payload.length, ...(verify ? {verified: result === 1} : {})}
      dosStatus(0)
    } catch (error) {
      dosStatus(failure)
      core._bw_c64_load_result(handle, 0, 0, 0, 4)
      lastLoad = {filename, error: error.message}
    }
  }

  function finishDriveSave() {
    const request = driveFilename()
    const filename = String.fromCharCode(...request)
    const replace = filename.startsWith('@0:')
    const name = request.subarray(replace ? 3 : filename.startsWith('0:') ? 2 : 0)
    const sequence = (lastSave?.sequence ?? 0) + 1
    let errorCode = 5, failure = 25
    try {
      if (!name.length) {
        errorCode = 8
        failure = 30
        throw Error('Missing filename')
      }
      if (!writable) {
        failure = 26
        throw Error('Mounted image is read-only')
      }
      if (outputNameInUse(name)) {
        failure = 60
        throw Error('Write file open')
      }
      const ramStart = core._bw_ram_ptr(handle)
      const zp = core._bw_cpu_reg(handle, 3)
      const start = peek(zp) | peek((zp + 1) & 255) << 8
      const end = core._bw_cpu_reg(handle, 4) | core._bw_cpu_reg(handle, 5) << 8
      if (end <= start) throw Error('SAVE needs a nonempty memory range')
      if (!replace && c64Disk.hasFile(name)) {
        errorCode = 2
        failure = 63
        throw Error('File already exists')
      }
      const program = new Uint8Array(end - start + 2)
      program.set([start & 255, start >> 8])
      program.set(core.HEAPU8.subarray(ramStart + start, ramStart + end), 2)
      writable.savePrg(name, program, {replace})
      c64Disk = openD64(writable.snapshot())
      lastSave = {filename, sequence, address: start, bytes: end - start}
      core._bw_c64_save_result(handle, 0)
      dosStatus(0)
    } catch (error) {
      const diskErrors = {'File is locked': 26, 'File type mismatch': 64, 'File already exists': 63}
      dosStatus(diskErrors[error.message] ?? (/disk is full|directory is full/.test(error.message) ? 72 : failure))
      lastSave = {filename, sequence, error: error.message}
      core._bw_c64_save_result(handle, errorCode)
    }
  }

  function finishDriveOpen() {
    const filename = String.fromCharCode(...driveFilename())
    const secondary = peek(0xb9)
    if (secondary === 15) {
      const logicalFile = peek(0xb8)
      const result = core._bw_c64_open_command(handle)
      lastOpen = result ? {filename, logicalFile, error: 'Could not open command channel'} :
        {filename, logicalFile, mode: 'command'}
      if (result) dosStatus(60)
      else if (filename) return dosCommand(filename.length <= 64 ? filename : '')
      return false
    }
    const direct = filename === '#' && secondary >= 2 && secondary <= 14
    let bytes, output, error = 0, detail, failure = 30
    if (secondary === 1 || secondary > 15) {
      error = 7
      detail = 'Use a sequential data channel on drive 8'
    } else if (!direct) {
      try {
        output = dataOutputRequest(filename)
        if (output && !writable) {
          error = 7
          detail = 'Mounted image is read-only'
          failure = 26
        } else if (output && outputNameInUse(output.name)) {
          error = 7
          detail = 'Write file open'
          failure = 60
        } else if (output) {
          if (output.mode === 'create') {
            if (c64Disk.hasFile(output.name)) {
              error = 2
              detail = 'File already exists'
              failure = 63
            }
          } else c64Disk.readDataForUpdate(output.name, output.type)
        } else {
          bytes = c64Disk.readDataFile(filename)
          if (!bytes) {
            error = 4
            detail = 'Data file not found'
            failure = 62
          }
        }
      } catch (cause) {
        error = 4
        detail = cause.message
        if (detail === 'File type mismatch') failure = 64
        if (detail === 'File is locked') failure = 26
        if (detail === 'Choose an existing closed file') failure = 62
      }
    }
    let result
    try {
      if (direct) {
        result = core._bw_c64_open_buffer(handle)
      } else if (output && !error) {
        result = withMedia([output.name], (ptr, size) => core._bw_c64_open_writer(handle, ptr, size))
      } else {
        result = withMedia([bytes?.length ? bytes : undefined],
          (ptr, size) => core._bw_c64_open_result(handle, ptr, size, error))
      }
    } catch (cause) {
      error = 5
      detail = cause.message
      result = core._bw_c64_open_result(handle, 0, 0, error)
    }
    const logicalFile = peek(0xb8)
    if (!result) {
      dosStatus(0)
      if (output) {
        outputRequests.set(logicalFile, output)
        lastOpen = {filename, logicalFile, mode: output.mode === 'create' ? 'write' : output.mode}
      } else if (direct) lastOpen = {filename, logicalFile, mode: 'buffer'}
      else lastOpen = {filename, logicalFile, bytes: bytes.length}
      return
    }
    dosStatus(result === error ? failure : 60)
    const reasons = {1: 'Too many open files', 2: 'File or channel already open', 6: 'Invalid logical file'}
    lastOpen = {filename, logicalFile, error: result === error ? detail : reasons[result] ?? 'Could not open file'}
  }

  function finishDriveClose() {
    const logicalFile = core._bw_c64_close_pending(handle)
    const request = outputRequests.get(logicalFile)
    const {mode, type} = request ?? {}
    outputRequests.delete(logicalFile)
    const nameAddress = core._bw_c64_close_name(handle) >>> 0
    const paddedName = core.HEAPU8.subarray(nameAddress, nameAddress + 17)
    const name = paddedName.subarray(0, paddedName.indexOf(0))
    const filename = String.fromCharCode(...name)
    const sequence = (lastSave?.sequence ?? 0) + 1
    try {
      if (!request) throw Error('Missing open write channel')
      const length = core._bw_c64_close_size(handle)
      if (length < 0) throw Error('Data file exceeded the output buffer')
      const dataAddress = core._bw_c64_close_data(handle) >>> 0
      writable.saveDataFile(name, core.HEAPU8.subarray(dataAddress, dataAddress + length), mode, type)
      c64Disk = openD64(writable.snapshot())
      lastSave = {filename, sequence, bytes: length, type}
      core._bw_c64_close_result(handle, 0)
      return 0
    } catch (error) {
      lastSave = {filename, sequence, error: error.message, type}
      core._bw_c64_close_result(handle, 5)
      return /disk is full|directory is full/.test(error.message) ? 72 : 25
    }
  }
  function setDrive8(catalog, writer, input) {
    c64Disk = catalog
    writable = writer
    readOnlyImage = input?.slice()
    lastLoad = lastSave = lastOpen = lastDos = undefined
    outputRequests.clear()
    core._bw_c64_drive8_load(handle, c64Disk ? 1 : 0)
  }
  return {
    mountDrive8(bytes, {writable: writeCopy = false} = {}) {
      if (writeCopy) {
        const writer = copyD64(bytes)
        setDrive8(openD64(writer.snapshot()), writer)
      } else {
        setDrive8(bytes === undefined ? undefined : openD64(bytes), undefined, bytes)
      }
    },
    newDrive8(title) {
      const writer = createD64(title)
      setDrive8(openD64(writer.snapshot()), writer)
    },
    exportDrive8() {
      if (!writable) throw Error('Mount a writable drive 8 disk first')
      return writable.snapshot()
    },
    servicePending() {
      if (!c64Disk) return
      if (core._bw_c64_load_pending(handle)) { finishDriveLoad(); return 'load' }
      if (core._bw_c64_save_pending(handle)) { finishDriveSave(); return 'save' }
      if (core._bw_c64_open_pending(handle)) return finishDriveOpen() ? 'save' : 'open'
      if (core._bw_c64_close_pending(handle)) {
        let failure = 0
        do {
          const status = finishDriveClose()
          if (!failure) failure = status
        } while (core._bw_c64_close_pending(handle))
        dosStatus(failure)
        return 'save'
      }
      if (core._bw_c64_dos_pending(handle)) return finishDosWrite() ? 'save' : 'dos'
    },
    snapshot() {
      if (!c64Disk) return undefined
      return {bytes: writable ? writable.snapshot() : readOnlyImage.slice(), writable: Boolean(writable)}
    },
    state() {
      return {
        ...(lastLoad ? {drive8: {...lastLoad}} : {}),
        ...(lastSave ? {drive8Save: {...lastSave}} : {}),
        ...(lastOpen ? {drive8Open: {...lastOpen}} : {}),
        ...(lastDos ? {drive8Dos: {...lastDos}} : {})
      }
    },
    catalog() {
      return c64Disk && {title: c64Disk.title, fileCount: c64Disk.fileCount,
        entries: c64Disk.entries.map(entry => ({...entry})), writable: Boolean(writable)}
    },
    readPrg(number) {
      if (!c64Disk) throw Error('Mount a drive 8 disk first')
      return c64Disk.readPrg(number)
    }
  }
}
