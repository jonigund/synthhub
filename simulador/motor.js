// Roda um instrumento (WebAssembly) na linha de áudio do navegador. A página manda os gestos por mensagem e recebe de
// volta a tela e as luzes, 30 vezes por segundo.
const BLOCO = 128;
const QUADRO = 44100 / 30;

function ligar(bytes) {
  const modulo = new WebAssembly.Module(bytes);
  let memoria;
  const vista = () => new DataView(memoria.buffer);
  // O pouco do sistema que o código pede: relógio, mensagens de texto (descartadas) e variáveis de ambiente (nenhuma).
  const sistema = {
    clock_time_get: (id, precisao, destino) => (vista().setBigUint64(destino, BigInt(Math.floor(currentTime * 1e9)), true), 0),
    environ_sizes_get: (n, tamanho) => (vista().setUint32(n, 0, true), vista().setUint32(tamanho, 0, true), 0),
    environ_get: () => 0,
    fd_write: (fd, lista, n, escrito) => {
      const v = vista();
      let total = 0;
      for (let i = 0; i < n; i++) total += v.getUint32(lista + i * 8 + 4, true);
      v.setUint32(escrito, total, true);
      return 0;
    },
    proc_exit: (codigo) => { throw new Error(`o instrumento parou (${codigo})`); },
  };
  const pedidos = {};
  for (const { module, name } of WebAssembly.Module.imports(modulo))
    (pedidos[module] ??= {})[name] = sistema[name] ?? (() => 8);
  const x = new WebAssembly.Instance(modulo, pedidos).exports;
  memoria = x.memory;
  x._initialize();
  x.iniciar();
  return x;
}

class Motor extends AudioWorkletProcessor {
  constructor() {
    super();
    this.x = null;
    this.novo = null;
    this.ganho = 1;
    this.amostras = 0;
    this.port.onmessage = ({ data }) => {
      if (data.abrir) this.novo = data.abrir;
      else if (this.x && !this.novo) this.x[data.f](...data.a);
    };
  }

  trocar() {
    const bytes = this.novo;
    this.novo = this.x = null;
    try {
      const x = ligar(bytes);
      this.port.postMessage({
        pronto: true,
        knobs: Array.from({ length: 8 }, (_, i) => x.ler_knob(i)),
        faders: Array.from({ length: 4 }, (_, i) => x.ler_fader(i)),
      });
      this.x = x;
      this.ganho = 1;
    } catch (erro) {
      this.port.postMessage({ erro: String(erro.message ?? erro) });
    }
  }

  process(entradas, [saida]) {
    if (this.novo && (!this.x || this.ganho <= 0)) this.trocar();
    const x = this.x;
    if (!x) return true;
    x.tocar(BLOCO);
    const esquerda = new Float32Array(x.memory.buffer, x.audio_e(), BLOCO);
    const direita = new Float32Array(x.memory.buffer, x.audio_d(), BLOCO);
    if (this.novo) { // o anterior some em 12 ms, para a troca não estalar
      for (let i = 0; i < BLOCO; i++) {
        this.ganho = Math.max(0, this.ganho - 1 / 512);
        saida[0][i] = esquerda[i] * this.ganho;
        if (saida[1]) saida[1][i] = direita[i] * this.ganho;
      }
      return true;
    }
    saida[0].set(esquerda);
    saida[1]?.set(direita);
    this.amostras += BLOCO;
    if (this.amostras >= QUADRO) {
      this.amostras -= QUADRO;
      x.quadro();
      const tela = new Uint8ClampedArray(x.memory.buffer, x.tela(), 240 * 240 * 4).slice();
      const luzes = new Uint32Array(x.memory.buffer, x.luzes(), 20).slice();
      this.port.postMessage({ tela, luzes }, [tela.buffer, luzes.buffer]);
    }
    return true;
  }
}
registerProcessor("synth-hub", Motor);
