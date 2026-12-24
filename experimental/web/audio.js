// The speaker's end of main_web.c's ring: 16-bit stereo frames at 44.1 kHz in the game's shared memory.
registerProcessor("ring", class extends AudioWorkletProcessor {
  constructor(o) {
    super();
    const { memory, ring, head, tail, size } = o.processorOptions;
    this.pcm = new Int16Array(memory, ring, size * 2);
    this.head = new Uint32Array(memory, head, 1);
    this.tail = new Uint32Array(memory, tail, 1);
    this.size = size;
  }
  process(_, [[left, right]]) {
    const at = Atomics.load(this.tail, 0), n = Math.min(left.length, (Atomics.load(this.head, 0) - at) >>> 0);
    for (let i = 0; i < n; ++i) {
      const k = ((at + i) >>> 0) % this.size * 2;
      left[i] = this.pcm[k] / 32768;
      right[i] = this.pcm[k + 1] / 32768;
    }
    Atomics.store(this.tail, 0, at + n);
    return true;
  }
});
