// Memory belongs to one instance, allocations belong to each session.
// Fresh typed views after every Wasm call survive linear memory growth.
export async function loadWasm(url, imports = {}) {
  const response = await fetch(url);
  if (!response.ok) throw Error(`Cannot load WebAssembly (HTTP ${response.status})`);
  const {instance} = await WebAssembly.instantiate(await response.arrayBuffer(), imports);
  return instance;
}

export class BloodMemory {
  constructor(exports) {
    this.e = exports;
    this.allocations = new Map();
  }
  alloc(count, bytes = 4) {
    const size = count * bytes;
    if (!Number.isSafeInteger(size) || size <= 0 || size > 0xffffffff)
      throw RangeError('Invalid Blood allocation size');
    const ptr = this.e.blood_alloc(size, 16);
    if (!ptr) throw Error('Blood buffer allocation failed');
    this.allocations.set(ptr, size);
    return ptr;
  }
  capacity(ptr, bytes = 4) { return this.allocations.get(ptr) / bytes; }
  free(ptr) {
    if (!this.allocations.has(ptr)) return;
    this.e.blood_free(ptr, this.allocations.get(ptr));
    this.allocations.delete(ptr);
  }
  floats(ptr, n = this.capacity(ptr)) {
    return new Float32Array(this.e.memory.buffer, ptr, n);
  }
  doubles(ptr, n = this.capacity(ptr, 8)) {
    return new Float64Array(this.e.memory.buffer, ptr, n);
  }
  release() {
    for (const ptr of this.allocations.keys()) this.free(ptr);
  }
  // IndexedMesh.write reports two sizes on the first attempt. Release all
  // staging allocations even on an exception or a rejected second attempt.
  indexedMesh(write, maxFloats = 65536, maxIndices = 16384) {
    maxFloats = Math.max(2, maxFloats);
    maxIndices = Math.max(1, maxIndices);
    for (let attempt = 0; attempt < 2; attempt++) {
      const positions = this.alloc(maxFloats);
      let elements;
      try {
        elements = this.alloc(maxIndices);
        const header = this.floats(positions, 2);
        header.fill(0);
        const n = write(positions, maxFloats, elements, maxIndices);
        const [nf, ni] = this.floats(positions, 2);
        if (!Number.isInteger(nf) || !Number.isInteger(ni) || nf <= 0 || ni <= 0)
          throw Error('Invalid indexed mesh header');
        if (nf + 2 <= maxFloats && ni <= maxIndices) {
          if (n !== ni) throw Error('Invalid index count');
          const vertices = this.floats(positions + 8, nf).slice();
          const indices = new Uint32Array(this.e.memory.buffer, elements, n).slice();
          return {vertices, indices};
        }
        maxFloats = nf + 2;
        maxIndices = ni;
      } finally {
        this.free(positions);
        this.free(elements);
      }
    }
    throw Error('Indexed mesh changed size during upload');
  }
}
