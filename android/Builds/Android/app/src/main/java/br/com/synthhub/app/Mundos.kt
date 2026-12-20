package br.com.synthhub.app

import androidx.compose.ui.graphics.Color

/** Ordem dos botões do painel (igual a ButtonId no motor). */
object B {
    const val FX = 0; const val SCALE = 1; const val CHORD = 2; const val LFO = 3; const val EDIT = 4
    const val GLOBE = 5; const val HOME = 6; const val SALVAR = 7; const val ARP = 8; const val SEQ = 9
    const val PLAY = 10; const val REC = 11; const val OITAVA_MENOS = 12; const val OITAVA_MAIS = 13
    const val KNOBS = 14; const val ESQ = 16; const val DIR = 17
}

class Pagina(val nome: String, val botao: Int)
class Roda(val nome: String, val knob: Int)

/** Como andar entre os sons: por passos de um knob ou por um par de botões. */
class Passo(val nome: String, val knob: Int = -1, val antes: Int = -1, val depois: Int = -1)

/**
 * Um sintetizador do app. `colunas` diz qual knob cada quarto da tela comanda: conferido firmware a firmware girando
 * cada knob e olhando a tela dele.
 */
class Mundo(
    val id: String,
    val nome: String,
    val frase: String,
    val cor: Color,
    val imagem: Int? = null,
    val nativo: Boolean = false,
    val colunas: IntArray = intArrayOf(0, 1, 2, 3),
    /** Colunas da tela principal, quando ela é dividida de outro jeito (a luz de HOME diz quando é ela). */
    val colunasInicio: IntArray? = null,
    val passo: Passo? = null,
    val rodas: List<Roda> = emptyList(),
    val paginas: List<Pagina> = emptyList(),
    val transporte: Boolean = false,
    val pads: Boolean = true,
    val escalas: Boolean = true,
    val oitava: Int = 1,
    val teste: Boolean = false,
)

private val TODOS = listOf(
    Mundo("atelier", "Atelier", "32 instrumentos: pianos, sinos, pads, cordas e órgãos", Color(0xFFE6B65D),
        nativo = true, pads = false),
    Mundo("sf2player", "Biblioteca", "Toca os seus arquivos SoundFont, com até quatro camadas", Color(0xFF6DB7C4),
        nativo = true, pads = false),
    Mundo("erik37", "Erik37", "Piano de cauda gravado em estúdio", Color(0xFFD9AE5F), R.drawable.mundo_erik37,
        passo = Passo("Piano", knob = 0),
        paginas = listOf(Pagina("‹ Página", B.ESQ), Pagina("Página ›", B.DIR), Pagina("Una corda", B.SCALE),
            Pagina("Sostenuto", B.CHORD), Pagina("Sustain", B.REC))),
    Mundo("fmini1", "FMini-1", "O som gordo do Minimoog Model D", Color(0xFFF07B2C), R.drawable.mundo_fmini1,
        passo = Passo("Preset", antes = B.ESQ, depois = B.DIR),
        rodas = listOf(Roda("Cursor", 5), Roda("Valor", 6)),
        paginas = listOf(Pagina("Filtro", B.HOME), Pagina("Osciladores", B.SCALE), Pagina("Envelopes", B.CHORD),
            Pagina("Modulação", B.LFO), Pagina("Efeitos", B.FX), Pagina("Arpejo", B.ARP),
            Pagina("Sequência", B.SEQ), Pagina("Preset", B.EDIT), Pagina("Global", B.GLOBE),
            Pagina("Salvar", B.SALVAR)),
        transporte = true),
    Mundo("smksynth", "SMKSynth", "Quatro sintetizadores empilhados, com sequenciador", Color(0xFF5AA5F5),
        R.drawable.mundo_smksynth, colunas = intArrayOf(5, 6, 7, 0),
        passo = Passo("Preset", knob = 3), rodas = listOf(Roda("Parte", 2), Roda("Tempo", 1)),
        paginas = listOf(Pagina("Tocar", B.SCALE), Pagina("Osciladores", B.EDIT), Pagina("Envelopes", B.CHORD),
            Pagina("LFO", B.LFO), Pagina("Efeitos", B.FX), Pagina("Arpejo", B.ARP), Pagina("Trilhas", B.SEQ),
            Pagina("Ondas", B.HOME), Pagina("Global", B.GLOBE), Pagina("Salvar", B.SALVAR)),
        transporte = true),
    Mundo("snoop37", "Snoop37", "Estúdio de batidas: três sintetizadores e bateria", Color(0xFF3D8BFF),
        R.drawable.mundo_snoop37, passo = Passo("Som", knob = 7),
        rodas = listOf(Roda("Trilha", 6), Roda("Tempo", 5)),
        paginas = listOf(Pagina("Início", B.HOME), Pagina("Amostra", B.EDIT), Pagina("Envelope", B.CHORD),
            Pagina("LFO", B.LFO), Pagina("Efeitos", B.FX), Pagina("Escala", B.SCALE), Pagina("Arpejo", B.ARP),
            Pagina("Passos", B.SEQ), Pagina("Global", B.GLOBE), Pagina("Salvar", B.SALVAR)),
        transporte = true),
    Mundo("skiff", "Skiff", "Seis trilhas para montar uma música inteira", Color(0xFFFF5A36),
        R.drawable.mundo_skiff, passo = Passo("Som", knob = 7),
        rodas = listOf(Roda("Trilha", 6), Roda("Tempo", 5)),
        paginas = listOf(Pagina("Início", B.HOME), Pagina("Mixer", B.GLOBE), Pagina("Editar", B.EDIT),
            Pagina("Envelope", B.CHORD), Pagina("LFO", B.LFO), Pagina("Efeitos", B.FX), Pagina("Escala", B.SCALE),
            Pagina("Arpejo", B.ARP), Pagina("Passos", B.SEQ), Pagina("Salvar", B.SALVAR)),
        transporte = true),
    Mundo("obervave", "OberVave", "Cordas e metais quentes de um polifônico dos anos 80", Color(0xFF4C8DD9),
        R.drawable.mundo_obervave, passo = Passo("Programa", knob = 7),
        rodas = listOf(Roda("Trilha", 6), Roda("Tempo", 5)),
        paginas = listOf(Pagina("Tocar", B.SCALE), Pagina("Osciladores", B.EDIT), Pagina("Envelopes", B.CHORD),
            Pagina("LFO", B.LFO), Pagina("Efeitos", B.FX), Pagina("Arpejo", B.ARP), Pagina("Trilhas", B.SEQ),
            Pagina("Mixer", B.HOME), Pagina("Global", B.GLOBE), Pagina("Salvar", B.SALVAR)),
        transporte = true),
    Mundo("s1vave", "S1Vave 2.0", "Baixos e solos ácidos, com duas trilhas", Color(0xFF12C98F),
        R.drawable.mundo_s1vave, passo = Passo("Programa", knob = 7),
        rodas = listOf(Roda("Trilha", 6), Roda("Tempo", 5)),
        paginas = listOf(Pagina("Estéreo", B.SCALE), Pagina("Osciladores", B.EDIT), Pagina("Envelopes", B.CHORD),
            Pagina("LFO", B.LFO), Pagina("Efeitos", B.FX), Pagina("Arpejo", B.ARP), Pagina("Trilhas", B.SEQ),
            Pagina("Tocar", B.HOME), Pagina("Global", B.GLOBE), Pagina("Salvar", B.SALVAR)),
        transporte = true),
    Mundo("fomni", "FoMni", "Acordes nas teclas pretas, cordas nas brancas e ritmo pronto", Color(0xFF1FA79B),
        R.drawable.mundo_fomni, passo = Passo("Ritmo", knob = 6),
        rodas = listOf(Roda("Tom", 7), Roda("Tempo", 5)),
        paginas = listOf(Pagina("Tocar", B.HOME), Pagina("Som", B.FX), Pagina("Acordes", B.SCALE),
            Pagina("Ritmo", B.SEQ), Pagina("Segurar acorde", B.ARP), Pagina("Ajustes", B.GLOBE),
            Pagina("Salvar", B.SALVAR)),
        transporte = true, escalas = false),
    Mundo("jr106", "Jr-106", "O polifônico de 1984, com chorus e 256 timbres", Color(0xFFE0463F),
        R.drawable.mundo_jr106, colunasInicio = intArrayOf(0, 1, 2, 3, 4, 5, 6, 7),
        passo = Passo("Timbre", antes = B.ESQ, depois = B.DIR),
        paginas = listOf(Pagina("Timbres", B.HOME), Pagina("Outros knobs", B.KNOBS), Pagina("Efeitos", B.FX),
            Pagina("Escala", B.SCALE), Pagina("Arpejo", B.ARP), Pagina("Sequência", B.SEQ),
            Pagina("Projeto", B.GLOBE), Pagina("Salvar", B.SALVAR)),
        transporte = true),
    Mundo("fmel1", "FMEL-1", "Seis fitas de Mellotron com cara de disco velho", Color(0xFF6F7FE0),
        passo = Passo("Fita", depois = B.HOME), rodas = listOf(Roda("Afinação", 7), Roda("Tempo", 6)),
        paginas = listOf(Pagina("Camada", B.SCALE), Pagina("Segurar", B.CHORD), Pagina("Fita velha", B.LFO),
            Pagina("Equalizador", B.EDIT), Pagina("Efeitos", B.FX), Pagina("Arpejo", B.ARP),
            Pagina("Sequência", B.SEQ), Pagina("Ajustes", B.GLOBE), Pagina("Salvar", B.SALVAR)),
        transporte = true, teste = true),
    Mundo("x0x", "X0X", "909, 808 e 303: as máquinas da pista de dança", Color(0xFFFF9A2E), R.drawable.mundo_x0x,
        passo = Passo("Padrão", knob = 7), rodas = listOf(Roda("Máquina", 6), Roda("Página", 5)),
        paginas = listOf(Pagina("Início", B.HOME), Pagina("Passos", B.SEQ), Pagina("Timbre", B.EDIT),
            Pagina("Mixer", B.LFO), Pagina("Efeitos", B.FX), Pagina("303 sozinho", B.ARP), Pagina("Ajustes", B.GLOBE),
            Pagina("Salvar", B.SALVAR)),
        transporte = true, escalas = false, oitava = 0),
    Mundo("zen1", "Zen-1", "Paisagens que tocam sozinhas", Color(0xFFF2879B), R.drawable.mundo_zen1,
        passo = Passo("Cenário", knob = 7), rodas = listOf(Roda("Clima", 6), Roda("Movimento", 5)),
        paginas = listOf(Pagina("Controles", B.FX), Pagina("Nova pintura", B.PLAY), Pagina("Estilo", B.GLOBE),
            Pagina("Dormir", B.SEQ)),
        pads = false),
    Mundo("smktron", "SMKTron", "Fitas de flauta, coro, violoncelo e vibrafone", Color(0xFF3FA08E),
        colunas = intArrayOf(5, 6, 7, 0), passo = Passo("Fita", depois = B.HOME),
        rodas = listOf(Roda("Tempo", 3)),
        paginas = listOf(Pagina("Camada", B.SCALE), Pagina("Segurar", B.CHORD), Pagina("Fita velha", B.LFO),
            Pagina("Equalizador", B.EDIT), Pagina("Efeitos", B.FX), Pagina("Grãos", B.ARP),
            Pagina("Sequência", B.SEQ), Pagina("Global", B.GLOBE)),
        transporte = true, teste = true),
)

fun mundosPara(ids: List<String>): List<Mundo> =
    TODOS.filter { it.id in ids } + ids.filter { id -> TODOS.none { it.id == id } }
        .map { Mundo(it, it, "Sintetizador", Color(0xFF9AA4B2)) }

/** Nomes dos controles do palco para os instrumentos com catálogo de sons. Nulo = o knob não faz nada neste som. */
fun nomesDosControles(mundo: Mundo, som: Int): List<Pair<Int, String>> {
    val nomes: List<String?> = if (mundo.id == "sf2player")
        listOf("Filtro", "Ressonância", "Ataque", "Soltura", "Reverb", "Chorus", "Brilho", "Volume")
    else when (som) { // mesma divisão de motores do Atelier
        0, 1, 2, 23, 24 -> listOf("Tom", null, "Sustain", "Brilho", "Chorus", "Reverb", "Honky", "Volume")
        3, 4, 25, 26 -> listOf("Tom", "Trêmolo", "Decaimento", "Ataque", "Chorus", "Reverb", null, "Volume")
        5, 14, 15, 16 -> listOf("Tom", null, "Decaimento", "Brilho", "Chorus", "Reverb", null, "Volume")
        in 6..13, 27 -> listOf(null, "Trêmolo", "Decaimento", null, "Chorus", "Reverb", null, "Volume")
        17, 18, 19, 28 -> listOf("Tom", "Ataque", null, "Corte", "Chorus", "Reverb", "Desafino", "Volume")
        20, 21, 29, 30 -> listOf(null, "Ataque", null, "Conjunto", "Chorus", "Reverb", "Desafino", "Volume")
        else -> listOf("Tom", "Clique", null, "Brilho", "Chorus", "Reverb", "Leslie", "Volume")
    }
    return nomes.mapIndexedNotNull { i, n -> n?.let { i to it } }
}
