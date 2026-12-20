// Abas pela parte depois do # (#simulador/jr106, #manual/live) e botões de baixar.
const secoes = [...document.querySelectorAll("main > section")];
const ligacoes = [...document.querySelectorAll(".topo nav a")];
let simulador;

async function abrirAba() {
  const [aba, resto] = location.hash.slice(1).split("/");
  const secao = secoes.find((s) => s.id === aba) ?? secoes[0];
  for (const s of secoes) s.hidden = s !== secao;
  for (const a of ligacoes) {
    if (a.hash === `#${secao.id}`) a.setAttribute("aria-current", "page");
    else a.removeAttribute("aria-current");
  }
  ligacoes.find((a) => a.hash === `#${secao.id}`)?.scrollIntoView({ block: "nearest", inline: "nearest" });
  const alvo = resto && document.getElementById(`${aba}/${resto}`);
  if (alvo) scrollTo({ top: alvo.getBoundingClientRect().top + scrollY - 100 });
  else scrollTo({ top: 0, behavior: "instant" });
  if (secao.id === "simulador") {
    simulador ??= await import("./simulador/simulador.js");
    simulador.mostrar(resto);
  } else simulador?.esconder();
  if (secao.id === "baixar") procurarVersao();
}

let procurou = false;
async function procurarVersao() {
  if (procurou) return;
  procurou = true;
  let arquivos = [], versao = "";
  try {
    const r = await fetch("https://api.github.com/repos/jonigund/synthhub/releases/latest");
    if (r.ok) ({ assets: arquivos, name: versao } = await r.json());
  } catch { /* sem rede: os botões continuam levando à página de versões */ }
  for (const carta of document.querySelectorAll("#downloads [data-arquivo]")) {
    const a = arquivos.find((x) => new RegExp(carta.dataset.arquivo).test(x.name));
    const estado = carta.querySelector(".estado"), botao = carta.querySelector(".acao");
    if (a) {
      botao.href = a.browser_download_url;
      botao.textContent = `Baixar (${Math.round(a.size / 1e6)} MB)`;
      estado.textContent = [versao, a.digest?.replace("sha256:", "SHA-256: ")].filter(Boolean).join(" · ");
    } else if (estado.textContent) {
      estado.textContent = "Ainda não publicado nesta página.";
      botao.classList.remove("forte");
    }
  }
}

// Modo Live de demonstração: os pads da foto e os nomes trocam a tela.
for (const demo of document.querySelectorAll(".ao-vivo")) {
  const tela = demo.querySelector(".ao-vivo-tela"), foto = tela.querySelector("img");
  const sons = [...demo.querySelectorAll(".ao-vivo-sons button")];
  const tocar = (i) => {
    const nome = sons[i].querySelector("strong").textContent;
    foto.src = `imagens/live-${i + 1}.webp`;
    foto.alt = `Modo Live no Android tocando o som ${nome}`;
    sons.forEach((s, k) => s.setAttribute("aria-pressed", k === i));
  };
  sons.forEach((som, i) => {
    som.addEventListener("click", () => tocar(i));
    som.addEventListener("pointerenter", () => { new Image().src = `imagens/live-${i + 1}.webp`; });
    const pad = document.createElement("button");
    pad.type = "button"; pad.tabIndex = -1; pad.setAttribute("aria-hidden", "true");
    pad.style.left = `${30.45 + i * 5.85}%`;
    pad.addEventListener("click", () => tocar(i));
    tela.append(pad);
  });
}

addEventListener("hashchange", abrirAba);
abrirAba();
