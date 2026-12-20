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

addEventListener("hashchange", abrirAba);
abrirAba();
