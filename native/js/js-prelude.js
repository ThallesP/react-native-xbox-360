class MessagePort {
  onmessage = null;
  peer = null;

  postMessage(data) {
    const { peer } = this;
    setImmediate(() => peer.onmessage?.({ data, target: peer }));
  }

  close() {
    this.peer.onmessage = null;
    this.onmessage = null;
  }
}

class MessageChannel {
  port1 = new MessagePort();
  port2 = new MessagePort();

  constructor() {
    this.port1.peer = this.port2;
    this.port2.peer = this.port1;
  }
}

globalThis.MessageChannel = MessageChannel;

const nativeAsUintN = BigInt.asUintN;

Object.defineProperty(BigInt, "asUintN", {
  value: function asUintN(bits, bigint) {
    const result = nativeAsUintN(bits, bigint);
    if (result >= 0n) return result;
    return result + (1n << BigInt(Math.trunc(Number(bits))));
  },
  writable: true,
  configurable: true,
});
