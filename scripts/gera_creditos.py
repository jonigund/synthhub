#!/usr/bin/env python3
"""Espalha licencas/creditos.json (fonte única) por todos os lugares que mostram licenças e créditos:

  src/ui/CreditosDados.inc   tela Sobre do computador
  Creditos.kt                tela Sobre do Android
  licencas/LICENCAS.md           tabela entre os marcadores "creditos"
  web/site/index.html        lista entre os marcadores "creditos"

Uso: python3 scripts/gera_creditos.py [--conferir]     (--conferir não grava; falha se algo estiver desatualizado)
"""
import html
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
KT = ROOT / "android/Builds/Android/app/src/main/java/br/com/synthhub/app/Creditos.kt"
AVISO = "Gerado por scripts/gera_creditos.py a partir de licencas/creditos.json. Não edite aqui."
NAO_COMERCIAL = {"fmel1", "smktron"}
GRUPOS = {"app": "O aplicativo", "instrumento": "Os instrumentos", "parte": "O que vem dentro dos instrumentos",
          "biblioteca": "Bibliotecas e fontes"}


def cpp(itens):
    def linha(i):
        campos = ", ".join(f'utf8(R"~({i[c]})~")' for c in ("licenca", "texto"))
        versao = "applicationVersion()" if i["versao"] == "@app" else f'utf8(R"~({i["versao"]})~")'
        return f'{{utf8(R"~({i["nome"]})~"), {versao}, {campos}}},\n'

    livres = "".join(linha(i) for i in itens if i.get("so") not in NAO_COMERCIAL | {"android"})
    teste = "".join(linha(i) for i in itens if i.get("so") in NAO_COMERCIAL)
    return (f"// {AVISO}\n// clang-format off\n{livres}#if defined(SYNTHHUB_INCLUDE_NONCOMMERCIAL) && "
            f"SYNTHHUB_INCLUDE_NONCOMMERCIAL\n{teste}#endif\n// clang-format on\n")


def kotlin(itens):
    def texto(t):
        return '"' + t.replace("\\", "\\\\").replace('"', '\\"').replace("$", "\\$") + '"'

    linhas = ""
    for i in itens:
        if i.get("so") == "computador":
            continue
        versao = "BuildConfig.VERSION_NAME" if i["versao"] == "@app" else texto(i["versao"])
        so = f', "{i["so"]}"' if i.get("so") in NAO_COMERCIAL else ""
        linhas += f'    Credito({texto(i["nome"])}, {versao}, {texto(i["licenca"])},\n        {texto(i["texto"])}{so}),\n'
    return (f"package br.com.synthhub.app\n\n/** {AVISO} */\nclass Credito(val nome: String, val versao: String, "
            f"val licenca: String, val texto: String, val so: String? = null)\n\nval CREDITOS = listOf(\n{linhas})\n")


def markdown(itens):
    saida = ""
    for grupo, titulo in GRUPOS.items():
        saida += f"\n### {titulo}\n\n| Componente | Versão | Licença | Créditos |\n| --- | --- | --- | --- |\n"
        for i in itens:
            if i["grupo"] == grupo:
                nome = f"[{i['nome']}]({i['link']})" if i.get("link") else i["nome"]
                saida += "| " + " | ".join(c.replace("|", "\\|") for c in (
                    nome, "a do app" if i["versao"] == "@app" else i["versao"] or "–", i["licenca"], i["texto"])) + " |\n"
    return saida + "\n"


def pagina(itens):
    saida = "\n"
    for grupo, titulo in GRUPOS.items():
        saida += f"<h2>{titulo}</h2>\n<div class=\"creditos\">\n"
        for i in itens:
            if i["grupo"] != grupo:
                continue
            nome = html.escape(i["nome"])
            if i.get("link"):
                nome = f'<a href="{html.escape(i["link"])}">{nome}</a>'
            versao = "" if i["versao"] in ("@app", "") else f" <small>{html.escape(i['versao'])}</small>"
            saida += (f"<article><h3>{nome}{versao}</h3><p class=\"licenca\">{html.escape(i['licenca'])}</p>"
                      f"<p>{html.escape(i['texto'])}</p></article>\n")
        saida += "</div>\n"
    return saida


def entre_marcadores(caminho, miolo):
    padrao = re.compile(r"(<!-- creditos: inicio[^>]*-->)(.*?)(<!-- creditos: fim -->)", re.S)
    texto = caminho.read_text()
    if not padrao.search(texto):
        raise SystemExit(f"{caminho}: faltam os marcadores de créditos")
    return padrao.sub(lambda m: m[1] + miolo + m[3], texto)


def main():
    itens = json.loads((ROOT / "licencas/creditos.json").read_text())
    for i in itens:
        if i["grupo"] not in GRUPOS or not i["nome"] or not i["licenca"] or not i["texto"]:
            raise SystemExit(f"creditos.json: item incompleto: {i.get('nome')}")
    md, site = ROOT / "licencas/LICENCAS.md", ROOT / "web/site/index.html"
    saidas = {ROOT / "src/ui/CreditosDados.inc": cpp(itens), KT: kotlin(itens), md: entre_marcadores(md, markdown(itens))}
    if site.exists():
        saidas[site] = entre_marcadores(site, pagina(itens))
    velhos = [c for c, t in saidas.items() if not c.exists() or c.read_text() != t]
    if "--conferir" in sys.argv:
        if velhos:
            raise SystemExit("Créditos desatualizados, rode scripts/gera_creditos.py: " +
                             ", ".join(str(c.relative_to(ROOT)) for c in velhos))
        return
    for c in velhos:
        c.write_text(saidas[c])
        print("atualizado:", c.relative_to(ROOT))


if __name__ == "__main__":
    main()
