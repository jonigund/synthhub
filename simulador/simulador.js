import { BOTOES, INSTRUMENTOS } from "./instrumentos.js";

const TECLADO = { a: 0, w: 1, s: 2, e: 3, d: 4, f: 5, t: 6, g: 7, y: 8, h: 9, u: 10, j: 11, k: 12, o: 13, l: 14, p: 15, "ç": 16 };
const PRETAS = new Set([1, 3, 6, 8, 10]);
const $ = (seletor) => document.querySelector(seletor);
const cria = (classe, texto = "", tipo = "div") => {
  const e = document.createElement(tipo);
  e.className = classe;
  if (texto) e.textContent = texto;
  return e;
};
const limita = (v, a = 0, b = 1) => Math.min(b, Math.max(a, v));

let audio, no, atual = null, pedido = 0, oitava = 12, primeira = 0;
const teclas = [], pads = [], botoes = [], knobs = [], faders = [], rodas = [], valores = Array(8).fill(0);
const manda = (f, ...a) => no?.port.postMessage({ f, a });

/* ---------- som ---------- */

async function ligarAudio() {
  if (!audio) {
    if (!window.AudioWorkletNode) throw new Error("este navegador não tem o recurso de áudio necessário");
    const novo = new AudioContext({ sampleRate: 44100, latencyHint: "interactive" });
    novo.resume(); // dentro do gesto da pessoa, antes de qualquer espera
    await novo.audioWorklet.addModule(new URL("motor.js", import.meta.url));
    no = new AudioWorkletNode(novo, "synth-hub", { numberOfInputs: 0, outputChannelCount: [2] });
    no.connect(novo.destination);
    no.port.onmessage = ({ data }) => recebe(data);
    audio = novo;
  }
  await audio.resume();
}

async function abrir(id) {
  const instrumento = INSTRUMENTOS.find((i) => i.id === id) ?? INSTRUMENTOS[0];
  const vez = ++pedido;
  pararExemplo();
  soltarTudo();
  escolher(instrumento);
  aviso(`Carregando ${instrumento.nome}…`);
  try {
    const [resposta] = await Promise.all([fetch(new URL(`${instrumento.id}.wasm`, import.meta.url)), ligarAudio()]);
    if (!resposta.ok) throw new Error(`arquivo não encontrado (${resposta.status})`);
    const bytes = await resposta.arrayBuffer();
    if (vez === pedido) no.port.postMessage({ abrir: bytes }, [bytes]);
  } catch (erro) {
    if (vez === pedido) aviso(`Não deu para ligar: ${erro.message}.`, "Tentar de novo");
  }
}

function recebe(d) {
  if (d.tela) {
    tela.putImageData(new ImageData(d.tela, 240, 240), 0, 0);
    acender(d.luzes);
  } else if (d.pronto) {
    $("#sim-capa").hidden = true;
    $("#sim").classList.add("ligado");
    if (!atual?.absoluto) d.knobs[4] = 1; // o volume geral nasce no máximo, como no app
    d.knobs.forEach((v, i) => { valores[i] = v; girar(i); });
    d.faders.forEach((v, i) => faders[i].poe(v));
  } else if (d.erro) aviso(`O instrumento não abriu: ${d.erro}.`, "Tentar de novo");
}

function aviso(texto, botao = "") {
  $("#sim-capa").hidden = false;
  $("#sim-aviso").textContent = texto;
  $("#sim-ligar").hidden = !botao;
  if (botao) $("#sim-ligar").textContent = botao;
}

/* ---------- painel ---------- */

const tela = $("#sim-tela").getContext("2d");

function segurar(e, f, i, forca) {
  let presos = 0;
  const poe = (ligado, v = 1) => {
    presos = ligado ? 1 : 0;
    e.classList.toggle("apertado", ligado);
    manda(f, i, f === "botao" ? +ligado : ligado ? v : 0);
  };
  e.addEventListener("pointerdown", (ev) => {
    ev.preventDefault();
    if (ev.button) return;
    if (ev.shiftKey) { // Shift + clique deixa preso, para combinar dois botões com o mouse
      const travar = !e.classList.contains("preso");
      e.classList.toggle("preso", travar);
      return poe(travar);
    }
    e.setPointerCapture(ev.pointerId);
    e.classList.remove("preso");
    poe(true, forca ? 0.8 : 1);
  });
  for (const fim of ["pointerup", "pointercancel"]) e.addEventListener(fim, () => presos && !e.classList.contains("preso") && poe(false));
  e.addEventListener("keydown", (ev) => { if ((ev.key === "Enter" || ev.key === " ") && !ev.repeat) { ev.preventDefault(); poe(true, 0.8); } });
  e.addEventListener("keyup", (ev) => { if (ev.key === "Enter" || ev.key === " ") poe(false); });
  e.addEventListener("contextmenu", (ev) => ev.preventDefault());
  e.solta = () => { e.classList.remove("preso"); if (presos) poe(false); };
}

function arrastar(e, mover, soltar) {
  let y = 0;
  e.addEventListener("pointerdown", (ev) => { ev.preventDefault(); e.focus(); y = ev.clientY; e.setPointerCapture(ev.pointerId); mover(0, ev); });
  e.addEventListener("pointermove", (ev) => { if (e.hasPointerCapture(ev.pointerId)) { mover(y - ev.clientY, ev); y = ev.clientY; } });
  for (const fim of ["pointerup", "pointercancel"]) e.addEventListener(fim, () => soltar?.());
  e.addEventListener("keydown", (ev) => {
    const passo = { ArrowUp: 4, ArrowRight: 4, ArrowDown: -4, ArrowLeft: -4 }[ev.key];
    if (passo) { ev.preventDefault(); mover(passo, ev); }
  });
}

function girar(i) {
  const fixo = i === 4 || atual?.absoluto;
  knobs[i].style.setProperty("--giro", `${fixo ? valores[i] * 270 - 135 : valores[i] * 12}deg`);
  knobs[i].setAttribute("aria-valuenow", fixo ? Math.round(valores[i] * 100) : Math.round(valores[i]));
}

function moverKnob(i, pixels) {
  if (i === 4 || atual?.absoluto) {
    valores[i] = limita(valores[i] + pixels / 160);
    manda("knob", i, valores[i], 0);
  } else { // os outros são giratórios sem fim, como no aparelho: andam em cliques
    const antes = Math.round(valores[i]);
    valores[i] += pixels / 4;
    const cliques = Math.round(valores[i]) - antes;
    if (cliques) manda("knob", i, cliques, 1);
  }
  girar(i);
}

function montarPainel() {
  for (let i = 0; i < 8; i++) {
    const caixa = cria("knob"), giro = cria("giro");
    giro.tabIndex = 0;
    giro.setAttribute("role", "slider");
    caixa.append(giro, cria("rotulo", `K${i + 1}`, "span"));
    arrastar(giro, (dy) => moverKnob(i, dy));
    giro.addEventListener("wheel", (ev) => { ev.preventDefault(); moverKnob(i, ev.deltaY < 0 ? 4 : -4); }, { passive: false });
    knobs.push(giro);
    $("#sim-knobs").append(caixa);
  }
  for (let i = 0; i < 16; i++) {
    const pad = cria("pad", "", "button");
    pad.setAttribute("aria-label", `Pad ${i + 1}`);
    pad.append(cria("", String(i + 1), "span"));
    segurar(pad, "pad", i, true);
    pads.push(pad);
    $("#sim-pads").append(pad);
  }
  BOTOES.forEach((nome, i) => {
    const botao = cria("botao", "", "button");
    botao.append(cria("nome", nome, "span"), cria("funcao", "", "small"));
    segurar(botao, "botao", i);
    botoes.push(botao);
    $(i >= 12 ? "#sim-botoes-tela" : "#sim-botoes").append(botao);
  });
  const deslizante = (pai, rotulo, aria, muda, volta) => {
    const caixa = cria("fader"), trilho = cria("trilho");
    let valor = volta ?? 0;
    trilho.tabIndex = 0;
    trilho.setAttribute("role", "slider");
    trilho.setAttribute("aria-label", aria);
    trilho.append(cria("puxador"));
    caixa.append(trilho, cria("rotulo", rotulo, "span"));
    const poe = (v) => { valor = v; trilho.style.setProperty("--v", v); trilho.setAttribute("aria-valuenow", Math.round(v * 100)); };
    arrastar(trilho, (dy) => { poe(limita(valor + dy / (trilho.clientHeight - 22))); muda(valor); },
      volta === undefined ? undefined : () => { poe(volta); muda(volta); });
    if (volta !== undefined) trilho.addEventListener("keyup", () => { poe(volta); muda(volta); });
    poe(valor);
    pai.append(caixa);
    return { poe, muda: (v) => { poe(v); muda(v); } };
  };
  rodas.push(deslizante($("#sim-rodas"), "PITCH", "Roda de pitch", (v) => manda("roda", 0, v * 2 - 1), 0.5));
  rodas.push(deslizante($("#sim-rodas"), "MOD", "Roda de modulação", (v) => manda("roda", 1, v)));
  for (let i = 0; i < 4; i++) faders.push(deslizante($("#sim-faders"), `F${i + 1}`, `Fader ${i + 1}`, (v) => manda("fader", i, v)));
}

/* ---------- teclado ---------- */

function montarTeclas() {
  const largura = $("#sim").clientWidth, total = largura < 560 ? 17 : largura < 820 ? 25 : 37;
  primeira = total === 37 ? 0 : limita(primeira, 0, 37 - total - ((37 - total) % 12 ? 0 : 0));
  const caixa = $("#sim-teclas");
  soltarTudo();
  caixa.replaceChildren();
  teclas.length = 0;
  const visiveis = Array.from({ length: total }, (_, i) => i + primeira).filter((i) => i < 37);
  const brancas = visiveis.filter((i) => !PRETAS.has(i % 12)).length;
  let posicao = 0;
  for (const i of visiveis) {
    const preta = PRETAS.has(i % 12), e = cria(preta ? "tecla preta" : "tecla");
    e.dataset.i = i;
    e.style.width = `${(100 / brancas) * (preta ? 0.6 : 1)}%`;
    e.style.left = `${(100 / brancas) * (preta ? posicao - 0.3 : posicao)}%`;
    if (!preta) posicao++;
    if (i % 12 === 0) e.append(cria("", `C${i / 12 + 3}`, "span"));
    teclas[i] = e;
    caixa.append(e);
  }
  $("#sim-oitavas").hidden = total === 37;
}

const tocando = new Map(); // dedo, tecla do computador ou nota MIDI -> tecla do painel
function tocar(origem, i, forca = 0.8) {
  const antes = tocando.get(origem);
  if (antes === i) return;
  soltar(origem);
  if (i === undefined || i < 0 || i > 36) return;
  tocando.set(origem, i);
  teclas[i]?.classList.add("apertada");
  manda("tecla", i, forca);
}
function soltar(origem) {
  const i = tocando.get(origem);
  if (i === undefined) return;
  tocando.delete(origem);
  if ([...tocando.values()].includes(i)) return;
  teclas[i]?.classList.remove("apertada");
  manda("tecla", i, 0);
}
function soltarTudo() {
  for (const origem of [...tocando.keys()]) soltar(origem);
  for (const e of [...pads, ...botoes]) e.solta();
}

function ligarTeclas() {
  const caixa = $("#sim-teclas");
  const naPosicao = (ev) => {
    const e = document.elementFromPoint(ev.clientX, ev.clientY)?.closest?.(".tecla");
    if (!e) return [];
    const r = e.getBoundingClientRect();
    return [+e.dataset.i, limita(0.45 + (0.55 * (ev.clientY - r.top)) / r.height, 0.3)];
  };
  caixa.addEventListener("pointerdown", (ev) => { ev.preventDefault(); caixa.setPointerCapture(ev.pointerId); tocar(`d${ev.pointerId}`, ...naPosicao(ev)); });
  caixa.addEventListener("pointermove", (ev) => { if (caixa.hasPointerCapture(ev.pointerId)) tocar(`d${ev.pointerId}`, ...naPosicao(ev)); });
  for (const fim of ["pointerup", "pointercancel"]) caixa.addEventListener(fim, (ev) => soltar(`d${ev.pointerId}`));
  caixa.addEventListener("contextmenu", (ev) => ev.preventDefault());
  const ativo = (ev) => !$("#simulador").hidden && !ev.ctrlKey && !ev.metaKey && !ev.altKey && !/^(INPUT|SELECT|TEXTAREA)$/.test(ev.target.tagName);
  addEventListener("keydown", (ev) => {
    if (!ativo(ev) || ev.repeat) return;
    const t = ev.key.toLowerCase();
    if (t in TECLADO) tocar(`t${t}`, TECLADO[t] + oitava);
    else if (t === "z" || t === "x") { soltarTudo(); oitava = limita(oitava + (t === "z" ? -12 : 12), 0, 24); }
  });
  addEventListener("keyup", (ev) => soltar(`t${ev.key.toLowerCase()}`));
  addEventListener("blur", soltarTudo);
  $("#sim-oitavas").addEventListener("click", (ev) => {
    const passo = +ev.target.dataset?.passo;
    if (passo) { primeira = limita(primeira + passo, 0, 24); montarTeclas(); }
  });
}

/* ---------- luzes ---------- */

const corCss = (c) => `rgb(${(c >> 16) & 255} ${(c >> 8) & 255} ${c & 255})`;
let luzesAntes = "";
function acender(l) {
  const chave = l.join();
  if (chave === luzesAntes) return;
  luzesAntes = chave;
  pads.forEach((p, i) => {
    const forte = Math.max((l[i] >> 16) & 255, (l[i] >> 8) & 255, l[i] & 255);
    p.style.setProperty("--luz", forte > 8 ? corCss(l[i]) : "transparent");
  });
  botoes.forEach((b, i) => {
    b.classList.toggle("aceso", (l[16] >>> i) & 1);
    b.classList.toggle("meia", (l[17] >>> i) & 1);
  });
  teclas.forEach((t, i) => t?.classList.toggle("acesa", i < 32 && ((l[18] | l[19]) >>> i) & 1));
}

/* ---------- exemplo, MIDI e escolha ---------- */

let relogios = [], exemploLigado = false;
function pararExemplo() {
  relogios.forEach(clearTimeout);
  relogios = [];
  for (const origem of [...tocando.keys()]) if (origem.startsWith("e")) soltar(origem);
  if (exemploLigado && atual?.exemplo?.ligar) toque("botao", atual.exemplo.ligar);
  exemploLigado = false;
  $("#sim-exemplo").textContent = "Ouvir um exemplo";
}
function toque(f, i) { manda(f, i, 1); setTimeout(() => manda(f, i, 0), 70); }
function tocarExemplo() {
  if (exemploLigado) return pararExemplo();
  const { teclas: notas = [], passo = 0, ligar, pads: passos = [] } = atual.exemplo;
  exemploLigado = true;
  $("#sim-exemplo").textContent = "Parar o exemplo";
  passos.forEach((p, i) => relogios.push(setTimeout(() => toque("pad", p), i * 110)));
  if (ligar) relogios.push(setTimeout(() => toque("botao", ligar), passos.length * 110 + 120));
  notas.forEach((grupo, n) => {
    grupo.forEach((i, v) => {
      relogios.push(setTimeout(() => tocar(`e${v}`, i, 0.75), 200 + n * passo));
      relogios.push(setTimeout(() => soltar(`e${v}`), 200 + n * passo + passo * 0.92));
    });
  });
  if (notas.length) relogios.push(setTimeout(pararExemplo, 400 + notas.length * passo));
  else atual.usouExemplo = true;
}

async function ligarMidi() {
  const botao = $("#sim-midi");
  try {
    const acesso = await navigator.requestMIDIAccess();
    const ouvir = () => {
      const entradas = [...acesso.inputs.values()];
      for (const e of entradas) e.onmidimessage = ({ data: [tipo, a, b] }) => {
        if ($("#simulador").hidden) return;
        const evento = tipo & 0xf0;
        if (evento === 0x90 && b) tocar(`m${a}`, a - 48, b / 127);
        else if (evento === 0x80 || evento === 0x90) soltar(`m${a}`);
        else if (evento === 0xe0) { const v = ((b << 7) | a) / 16383; rodas[0].poe(v); manda("roda", 0, v * 2 - 1); }
        else if (evento === 0xb0 && a === 1) rodas[1].muda(b / 127);
        else if (evento === 0xb0 && a === 64) manda("pedal", b / 127);
      };
      botao.textContent = entradas.length ? `MIDI: ${entradas.map((e) => e.name).join(", ")}` : "MIDI: conecte um teclado";
    };
    acesso.onstatechange = ouvir;
    ouvir();
  } catch {
    botao.textContent = "MIDI bloqueado no navegador";
  }
}

function escolher(instrumento) {
  atual = instrumento;
  $("#sim").style.setProperty("--cor", instrumento.cor);
  $("#sim-nome").textContent = instrumento.nome;
  $("#sim-frase").textContent = instrumento.frase;
  $("#sim-dica").textContent = instrumento.dica;
  $("#sim-exemplo").hidden = !instrumento.exemplo;
  for (const b of $("#sim-lista").children) b.setAttribute("aria-pressed", b.dataset.id === instrumento.id);
  botoes.forEach((b, i) => {
    const funcao = instrumento.botoes[i] ?? "";
    b.lastChild.textContent = funcao;
    b.setAttribute("aria-label", funcao ? `${BOTOES[i]}: ${funcao}` : BOTOES[i]);
  });
  knobs.forEach((k, i) => {
    const nome = instrumento.knobs[i] ?? (i === 4 ? "VOLUME" : "");
    k.nextSibling.textContent = nome || `K${i + 1}`;
    k.setAttribute("aria-label", nome ? `K${i + 1}, ${nome.toLowerCase()}` : `K${i + 1}`);
  });
}

montarPainel();
ligarTeclas();
for (const i of INSTRUMENTOS) {
  const b = cria("", i.nome, "button");
  b.dataset.id = i.id;
  b.style.setProperty("--cor", i.cor);
  b.addEventListener("click", () => { history.replaceState(null, "", `#simulador/${i.id}`); abrir(i.id); });
  $("#sim-lista").append(b);
}
escolher(INSTRUMENTOS[0]);
$("#sim-ligar").addEventListener("click", () => abrir(atual.id));
$("#sim-exemplo").addEventListener("click", async () => { if ($("#sim-capa").hidden) tocarExemplo(); else await abrir(atual.id); });
$("#sim-midi").hidden = !navigator.requestMIDIAccess;
$("#sim-midi").addEventListener("click", ligarMidi);
new ResizeObserver(montarTeclas).observe($("#sim"));

/** Chamado pela página ao entrar ou sair da aba. */
export function mostrar(id) {
  if (id && id !== atual.id) audio ? abrir(id) : escolher(INSTRUMENTOS.find((i) => i.id === id) ?? atual);
  audio?.resume();
}
export function esconder() {
  if (!audio) return;
  pararExemplo();
  soltarTudo();
  audio.suspend();
}
