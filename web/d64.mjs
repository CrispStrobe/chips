// SPDX-License-Identifier: MPL-2.0
// D64 images are sector dumps. See VICE manual §17.5.
export const D64_LIMIT = 206114
const tracksForSize = new Map([
  [174848, 35], [175531, 35], [196608, 40],
  [197376, 40], [205312, 42], [206114, 42]
])
const sectorsOnTrack = track => track <= 17 ? 21 : track <= 24 ? 19 : track <= 30 ? 18 : 17
const offsets = [0, 0]
for (let track = 1; track <= 42; track++)
  offsets.push(offsets[track] + sectorsOnTrack(track) * 256)
const bam = offsets[18]
const standardSize = offsets[36]

function bitmap(track, sector) {
  return bam + track * 4 + 1 + (sector >> 3)
}
function allocate(bytes, track, sector) {
  bytes[bam + track * 4]--
  bytes[bitmap(track, sector)] &= ~(1 << (sector & 7))
}
function free(bytes, track, sector) {
  return bytes[bitmap(track, sector)] & (1 << (sector & 7))
}

function stripPadding(bytes) {
  let end = bytes.length
  while (end && bytes[end - 1] === 0xa0) end--
  return bytes.subarray(0, end)
}

function diskName(bytes) {
  return Array.from(stripPadding(bytes), value =>
    value >= 32 && value <= 126 ? String.fromCharCode(value) :
      '[' + value.toString(16).toUpperCase().padStart(2, '0') + ']'
  ).join('')
}

const directoryTypes = ['DEL', 'SEQ', 'PRG', 'USR', 'REL']

function matches(name, pattern) {
  for (let i = 0; i < pattern.length; i++) {
    const key = pattern[i]
    if (key === 42) return true
    if (i >= name.length || (key !== 63 && key !== name[i])) return false
  }
  return pattern.length === name.length
}

function sameName(left, right) {
  return left.length === right.length && left.every((byte, i) => byte === right[i])
}

function checkWritableName(name) {
  if (!(name instanceof Uint8Array) || name.length < 1 || name.length > 16 ||
      name.some(byte => byte < 0x20 || (byte >= 0x7f && byte <= 0xa0) || ',:*?"$@'.includes(String.fromCharCode(byte))))
    throw Error('Use a filename of 1–16 characters without wildcards or DOS syntax')
}

const streamTypes = {S: 'SEQ', P: 'PRG', U: 'USR'}

export function dataOutputRequest(request) {
  const match = /^(?:(@0:)|0:)?([^,:]+), *(?:(?:(S(?:EQ)?|P(?:RG)?|U(?:SR)?) *, *)?(A)|(S(?:EQ)?|P(?:RG)?|U(?:SR)?) *, *W(?:RITE)?) *$/.exec(request)
  if (!match) return undefined
  const [, replace, filename, appendType, append, writeType] = match
  if (replace && append) throw Error('Choose append or replacement')
  const name = Uint8Array.from(filename, char => char.charCodeAt(0))
  checkWritableName(name)
  return {name, mode: append ? 'append' : replace ? 'replace' : 'create',
    type: streamTypes[(appendType || writeType || 'S')[0]]}
}

export function sequentialOutputRequest(request) {
  const result = dataOutputRequest(request)
  if (result?.type === 'SEQ') return {name: result.name, mode: result.mode}
}

function countFree(bytes, track) {
  let count = 0
  for (let sector = 0; sector < sectorsOnTrack(track); sector++) {
    if (free(bytes, track, sector)) count++
  }
  return count
}

function directoryText(bytes) {
  // Preserve printable PETSCII glyphs without injecting control codes or quotes.
  return Array.from(bytes, value =>
    value === 0xa0 || value === 0 ? 32 :
      value === 34 || value < 32 || (value >= 0x7f && value < 0xa0) ? 63 : value)
}

export function openD64(input) {
  const tracks = input instanceof Uint8Array && tracksForSize.get(input.length)
  if (!tracks) throw Error('Choose a 35-, 40- or 42-track D64 image')
  const bytes = Uint8Array.from(input)
  const sectorBytes = offsets[tracks + 1]
  function sector(track, index) {
    if (!Number.isInteger(track) || track < 1 || track > tracks ||
        !Number.isInteger(index) || index < 0 || index >= sectorsOnTrack(track))
      throw Error('Invalid D64 sector ' + track + '/' + index)
    const address = offsets[track] + index * 256
    if (bytes.length > sectorBytes && bytes[sectorBytes + address / 256] !== 1)
      throw Error('D64 error map marks sector ' + track + '/' + index + ' unreadable')
    return bytes.subarray(address, address + 256)
  }

  const header = sector(18, 0)
  const title = diskName(header.subarray(0x90, 0xa0))
  const directory = new Set([0])
  const files = [], programs = []
  let track = 18, index = 1
  while (track) {
    if (track !== 18 || directory.has(index)) throw Error('Invalid D64 directory chain')
    const data = sector(track, index)
    directory.add(index)
    for (let offset = 0; offset < 256; offset += 32) {
      const flags = data[offset + 2]
      if (!flags) continue
      const file = {
        flags,
        type: directoryTypes[flags & 7] ?? '???',
        nameBytes: stripPadding(data.subarray(offset + 5, offset + 21)),
        blocks: data[offset + 30] | data[offset + 31] << 8,
        track: data[offset + 3],
        index: data[offset + 4]
      }
      files.push(file)
      if ((flags & 0x8f) === 0x82) programs.push(file)
    }
    track = data[0]
    index = data[1]
  }

  function readFile(file) {
    const chunks = []
    const visited = new Set()
    let {track, index} = file
    if (!track) throw Error('Missing D64 file chain')
    let length = 0
    while (track) {
      const key = track * 256 + index
      if (visited.has(key) || (track === 18 && directory.has(index)))
        throw Error('Invalid D64 file chain')
      visited.add(key)
      const data = sector(track, index)
      track = data[0]
      index = data[1]
      if (!track && !index) throw Error('Invalid D64 final sector length')
      const chunk = track ? data.subarray(2) : data.subarray(2, index + 1)
      chunks.push(chunk)
      length += chunk.length
    }
    const result = new Uint8Array(length)
    let offset = 0
    for (const chunk of chunks) {
      result.set(chunk, offset)
      offset += chunk.length
    }
    return result
  }

  let blocksFree
  if (tracks === 35 && header[2] === 0x41 && [...directory].every(index => !free(bytes, 18, index))) {
    let count = 0
    for (let track = 1; track <= 35; track++) {
      const blocks = countFree(bytes, track)
      if (header[track * 4] !== blocks) { count = undefined; break }
      if (track !== 18) count += blocks
    }
    blocksFree = count
  }

  function readStream(request, expectedType) {
    const match = /^(?:0:)?([^,:]+)(?:, *(?:(S(?:EQ)?|P(?:RG)?|U(?:SR)?)(?: *, *R(?:EAD)?)?|R(?:EAD)?) *)?$/.exec(request)
    const type = match?.[2] && streamTypes[match[2][0]]
    if (!match || (expectedType && type && type !== expectedType))
      throw Error(expectedType ? 'Use a sequential filename with optional ,S,R' : 'Use a filename with optional type and read mode')
    const wanted = expectedType || type
    const pattern = Uint8Array.from(match[1], char => char.charCodeAt(0))
    const file = files.find(({flags, nameBytes, type: kind}) =>
      (flags & 0x8f) >= 0x81 && (flags & 0x8f) <= 0x83 && (!wanted || kind === wanted) && matches(nameBytes, pattern))
    return file && readFile(file)
  }
  function readDataForUpdate(name, type) {
    const matching = files.filter(({nameBytes}) => sameName(nameBytes, name))
    if (matching.length !== 1 || !(matching[0].flags & 0x80))
      throw Error('Choose an existing closed file')
    if (matching[0].type !== type) throw Error('File type mismatch')
    if (matching[0].flags & 0x40) throw Error('File is locked')
    return readFile(matching[0])
  }

  return {
    title,
    tracks,
    readSector(track, index) { return sector(track, index).slice() },
    fileCount: files.length,
    entries: programs.map(({nameBytes, blocks}, i) => ({number: i + 1, name: diskName(nameBytes), blocks})),
    hasFile(name) {
      return files.some(({nameBytes}) => sameName(nameBytes, name))
    },
    findPrg(pattern) {
      if (!(pattern instanceof Uint8Array) || !pattern.length) return undefined
      const index = programs.findIndex(({nameBytes}) => matches(nameBytes, pattern))
      return index < 0 ? undefined : index + 1
    },
    directoryPrg(address, request = '$') {
      if (!Number.isInteger(address) || address < 0 || address >= 65536) throw Error('Invalid directory load address')
      const filter = /^\$(?:0)?(?::([^=]*?)(?: *= *([DSPUR]) *)?)?$/.exec(request)
      if (!filter) throw Error('Use $, $0 or $0:pattern[=type] for a D64 directory')
      const pattern = Uint8Array.from(filter[1] || '*', char => char.charCodeAt(0))
      const wantedType = filter[2]
      const program = [address & 255, address >> 8]
      const text = new TextEncoder()
      function line(number, data) {
        const next = address + program.length - 2 + data.length + 5
        if (next + 2 > 65536) throw Error('Directory exceeds C64 memory')
        program.push(next & 255, next >> 8, number & 255, number >> 8, ...data, 0)
      }
      line(0, [34, ...directoryText(header.subarray(0x90, 0xa0)), 34, 32,
        ...directoryText(header.subarray(0xa2, 0xa7))])
      for (const {flags, type, nameBytes, blocks} of files) {
        if ((wantedType && type[0] !== wantedType) || !matches(nameBytes, pattern)) continue
        const quotedName = [34, ...directoryText(nameBytes), 34]
        const padding = ' '.repeat(16 - nameBytes.length)
        const marker = flags & 0x80 ? ' ' : '*'
        const lock = flags & 0x40 ? '<' : ' '
        line(blocks, [32, ...quotedName, ...text.encode(padding + marker + type + lock)])
      }
      if (blocksFree !== undefined) line(blocksFree, text.encode('BLOCKS FREE.'))
      program.push(0, 0)
      return Uint8Array.from(program)
    },
    readPrg(number) {
      if (!Number.isInteger(number) || number < 1 || number > programs.length)
        throw Error('Choose a PRG entry from this disk')
      const file = programs[number - 1]
      const prg = readFile(file)
      if (prg.length < 3) throw Error('D64 PRG has no load address or payload')
      return prg
    },
    copySource(name) {
      const file = files.find(({nameBytes}) => sameName(nameBytes, name))
      if (!file) return undefined
      if (!(file.flags & 0x80) || !['PRG', 'SEQ', 'USR'].includes(file.type))
        throw Error('Copy requires a closed PRG, SEQ or USR file')
      return {type: file.flags & 7, bytes: readFile(file)}
    },
    readDataForUpdate,
    readSequentialForUpdate(name) { return readDataForUpdate(name, 'SEQ') },
    readSequential(request) { return readStream(request, 'SEQ') },
    readDataFile(request) { return readStream(request) }
  }
}

function resetDirectory(image, title, id) {
  if (typeof title !== 'string' || !/^[ -~]{1,16}$/.test(title))
    throw Error('Use 1–16 printable ASCII characters for the disk title')
  image.fill(0, bam, bam + 512)
  image.set([18, 1, 0x41, 0], bam)
  image.fill(0xa0, bam + 0x90, bam + 0xab)
  image.set(new TextEncoder().encode(title.toUpperCase()), bam + 0x90)
  image.set(id, bam + 0xa2)
  image.set([0xa0, 0x32, 0x41], bam + 0xa4)
  image.set([0, 0xff], bam + 256)
  for (let track = 1; track <= 35; track++) {
    image[bam + track * 4] = sectorsOnTrack(track)
    for (let sector = 0; sector < sectorsOnTrack(track); sector++) {
      image[bitmap(track, sector)] |= 1 << (sector & 7)
    }
  }
  allocate(image, 18, 0)
  allocate(image, 18, 1)
}

export function createD64(title = 'CRISPEMU', id = '01') {
  if (typeof id !== 'string' || !/^[ -~]{2}$/.test(id))
    throw Error('Use two printable ASCII characters for the disk ID')
  const image = new Uint8Array(standardSize)
  resetDirectory(image, title, new TextEncoder().encode(id.toUpperCase()))
  return writableD64(image)
}

export function copyD64(input) {
  if (!(input instanceof Uint8Array) || input.length !== standardSize)
    throw Error('Writable copies require a standard 35-track D64 without an error map')
  const image = Uint8Array.from(input)
  if (image[bam] !== 18 || image[bam + 1] !== 1 || image[bam + 2] !== 0x41)
    throw Error('Writable copies require a standard 1541 directory and allocation map')
  for (let track = 1; track <= 35; track++) {
    if (image[bam + track * 4] !== countFree(image, track)) throw Error('Inconsistent D64 free-sector count on track ' + track)
  }

  // Leave extra allocations alone until the guest explicitly runs VALIDATE.
  claimedSectors(image)
  return writableD64(image)
}

function claimedSectors(image) {
  const used = new Set()
  function claim(track, sector) {
    if (track < 1 || track > 35 || sector >= sectorsOnTrack(track))
      throw Error('Invalid D64 sector ' + track + '/' + sector)
    const address = offsets[track] + sector * 256
    if (used.has(address) || free(image, track, sector))
      throw Error('D64 sector ' + track + '/' + sector + ' overlaps or is marked free')
    used.add(address)
    return address
  }
  claim(18, 0)
  let dirTrack = 18, dirSector = 1
  while (dirTrack) {
    if (dirTrack !== 18) throw Error('Invalid D64 directory track')
    const base = claim(dirTrack, dirSector)
    for (let off = base; off < base + 256; off += 32) {
      const type = image[off + 2]
      if (!type) continue
      const kind = type & 0x3f
      if (!(type & 0x80) || kind < 1 || kind > 3 ||
          image.subarray(off + 21, off + 30).some(byte => byte !== 0))
        throw Error('Writable copies support closed SEQ, PRG and USR files with standard directory entries')
      let track = image[off + 3], sector = image[off + 4]
      let count = 0
      while (track) {
        const address = claim(track, sector)
        track = image[address]
        sector = image[address + 1]
        count++
      }
      if (!count || !sector || count !== (image[off + 30] | image[off + 31] << 8))
        throw Error('Invalid D64 file chain or block count')
    }
    dirTrack = image[base]
    dirSector = image[base + 1]
  }
  return used
}

// These helpers operate on owned, validated images.
function *directorySlots(bytes) {
  for (let sector = 1; sector;) {
    const base = bam + sector * 256
    for (let slot = base; slot < base + 256; slot += 32) yield slot
    sector = bytes[base + 1]
  }
}

function releaseChain(bytes, slot) {
  let track = bytes[slot + 3], sector = bytes[slot + 4]
  while (track) {
    const base = offsets[track] + sector * 256
    bytes[bam + track * 4]++
    bytes[bitmap(track, sector)] |= 1 << (sector & 7)
    track = bytes[base]
    sector = bytes[base + 1]
  }
}

function writableD64(image) {
  function writeFile(name, bytes, type, replace = false) {
    checkWritableName(name)
    if (!(bytes instanceof Uint8Array) || bytes.length > 664 * 254)
      throw Error('Invalid D64 file length')
    const next = image.slice()
    let slot = 0, existing, directorySector = 1
    while (true) {
      const base = bam + directorySector * 256
      for (let off = base; off < base + 256; off += 32) {
        if (next[off + 2] === 0) {
          if (!slot) slot = off
        } else {
          const stored = stripPadding(next.subarray(off + 5, off + 21))
          if (sameName(stored, name)) {
            if (!replace || existing) throw Error('File already exists')
            existing = off
          }
        }
      }
      if (!next[base]) {
        if (slot || existing) break
        let extra = 1
        while (extra < sectorsOnTrack(18) && !free(next, 18, extra)) extra++
        if (extra >= sectorsOnTrack(18)) throw Error('D64 directory is full')
        next.set([18, extra], base)
        allocate(next, 18, extra)
        slot = bam + extra * 256
        next.fill(0, slot, slot + 256)
        next.set([0, 0xff], slot)
        break
      }
      directorySector = next[base + 1]
    }
    if (existing) {
      const flags = next[existing + 2]
      if (flags & 0x40) throw Error('File is locked')
      if ((flags & 0x8f) !== type) throw Error('File type mismatch')
      slot = existing
      releaseChain(next, slot)
    }
    const blocks = []
    const needed = Math.max(1, Math.ceil(bytes.length / 254))
    for (let track = 1; track <= 35 && blocks.length < needed; track++) {
      if (track === 18) continue
      for (let sector = 0; sector < sectorsOnTrack(track) && blocks.length < needed; sector++) {
        if (!free(next, track, sector)) continue
        allocate(next, track, sector)
        blocks.push([track, sector])
      }
    }
    if (blocks.length !== needed) throw Error('D64 disk is full')
    for (let i = 0; i < blocks.length; i++) {
      const [track, sector] = blocks[i]
      const base = offsets[track] + sector * 256
      const part = bytes.subarray(i * 254, (i + 1) * 254)
      next.fill(0, base, base + 256)
      next.set(blocks[i + 1] ?? [0, part.length + 1], base)
      next.set(part, base + 2)
    }
    next.fill(0, slot + 2, slot + 32)
    next.set([type, ...blocks[0]], slot + 2)
    next.fill(0xa0, slot + 5, slot + 21)
    next.set(name, slot + 5)
    next.set([needed & 255, needed >> 8], slot + 30)
    image = next
  }

  function copyFiles(names, to) {
    if (!Array.isArray(names) || names.length < 1 || names.length > 4)
      throw Error('Choose one to four source files')
    checkWritableName(to)
    for (const name of names) checkWritableName(name)
    const disk = openD64(image)
    if (disk.hasFile(to)) return 63
    const sources = names.map(name => disk.copySource(name))
    if (sources.some(source => !source)) return 62
    const [{type, bytes}] = sources
    if (sources.length === 1) {
      writeFile(to, bytes, 0x80 | type)
      return 0
    }
    if (type === 2 || sources.some(source => source.type !== type)) return 64
    const length = sources.reduce((sum, source) => sum + source.bytes.length, 0)
    if (length > 664 * 254) throw Error('D64 disk is full')
    const joined = new Uint8Array(length)
    let offset = 0
    for (const source of sources) {
      joined.set(source.bytes, offset)
      offset += source.bytes.length
    }
    writeFile(to, joined, 0x80 | type)
    return 0
  }

  function savePrg(name, program, {replace = false} = {}) {
    if (!(program instanceof Uint8Array) || program.length < 3 || program.length > 65537)
      throw Error('Invalid PRG length')
    const address = program[0] | program[1] << 8
    if (address + program.length - 2 > 65536) throw Error('PRG exceeds C64 memory')
    writeFile(name, program, 0x82, replace)
  }

  function saveDataFile(name, bytes, mode, type) {
    const kind = directoryTypes.indexOf(type)
    if (kind < 1 || kind > 3) throw Error('Choose SEQ, PRG or USR output')
    if (!['create', 'append', 'replace'].includes(mode)) throw Error('Unknown sequential write mode')
    if (!(bytes instanceof Uint8Array)) throw Error('Invalid D64 file contents')
    const replace = mode !== 'create'
    if (replace) {
      const previous = openD64(image).readDataForUpdate(name, type)
      if (mode === 'append') {
        if (previous.length + bytes.length > 664 * 254) throw Error('D64 disk is full')
        const combined = new Uint8Array(previous.length + bytes.length)
        combined.set(previous)
        combined.set(bytes, previous.length)
        bytes = combined
      }
    }
    if (type === 'PRG') savePrg(name, bytes, {replace})
    else writeFile(name, bytes, 0x80 | kind, replace)
  }

  return {
    snapshot() { return image.slice() },
    clearDirectory(title) {
      const next = image.slice()
      resetDirectory(next, title, image.subarray(bam + 0xa2, bam + 0xa4))
      image = next
    },
    renameFile(from, to) {
      checkWritableName(from)
      checkWritableName(to)
      let found
      for (const slot of directorySlots(image)) {
        const flags = image[slot + 2]
        if (!flags) continue
        const name = stripPadding(image.subarray(slot + 5, slot + 21))
        if (sameName(name, to)) return 63
        if (sameName(name, from)) {
          if (found || (flags & 0x80) === 0) return 60
          if (flags & 0x40) return 26
          found = slot
        }
      }
      if (!found) return 62
      const next = image.slice()
      next.fill(0xa0, found + 5, found + 21)
      next.set(to, found + 5)
      image = next
      return 0
    },
    copyFile(from, to) { return copyFiles([from], to) },
    copyFiles,
    reclaimUnusedBlocks() {
      const used = claimedSectors(image)
      const next = image.slice()
      let reclaimed = 0
      for (let track = 1; track <= 35; track++) {
        for (let sector = 0; sector < sectorsOnTrack(track); sector++) {
          const address = offsets[track] + sector * 256
          if (used.has(address) || free(next, track, sector)) continue
          next[bam + track * 4]++
          next[bitmap(track, sector)] |= 1 << (sector & 7)
          reclaimed++
        }
      }
      if (reclaimed) image = next
      return reclaimed
    },
    scratchFiles(...patterns) {
      if (!patterns.length || patterns.some(pattern => !(pattern instanceof Uint8Array) || !pattern.length))
        throw Error('Choose a scratch pattern')
      const next = image.slice()
      let count = 0
      for (const slot of directorySlots(next)) {
        const flags = next[slot + 2]
        if (!(flags & 0x80) || (flags & 0x40)) continue
        const name = stripPadding(next.subarray(slot + 5, slot + 21))
        if (!patterns.some(pattern => matches(name, pattern))) continue
        releaseChain(next, slot)
        next[slot + 2] = 0
        count++
      }
      image = next
      return count
    },
    savePrg,
    saveDataFile,
    saveSequential(name, bytes, mode = 'create') { saveDataFile(name, bytes, mode, 'SEQ') }
  }
}
