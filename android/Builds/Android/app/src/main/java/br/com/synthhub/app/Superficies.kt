package br.com.synthhub.app

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.positionInRoot
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.systemGestureExclusion
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.BlendMode
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.clipRect
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.input.pointer.changedToDownIgnoreConsumed
import androidx.compose.ui.input.pointer.changedToUpIgnoreConsumed
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/** Vários dedos ao mesmo tempo, cada um com a sua história. `tocar` devolve o que aquele dedo carrega. */
@Composable
private fun <T : Any> Modifier.dedos(
    chave: Any, rastro: Rastro, tocar: (Offset, IntSize) -> T?, mover: (T, Offset, IntSize) -> T?, soltar: (T) -> Unit,
): Modifier {
    val t by rememberUpdatedState(tocar); val m by rememberUpdatedState(mover); val s by rememberUpdatedState(soltar)
    return this.systemGestureExclusion().pointerInput(chave) {
        val ativos = HashMap<Long, T>()
        awaitPointerEventScope {
            try {
                while (true) for (c in awaitPointerEvent().changes) {
                    val id = c.id.value
                    if (c.changedToDownIgnoreConsumed()) { t(c.position, size)?.let { ativos[id] = it }; rastro.deixar(c.position) }
                    else if (c.changedToUpIgnoreConsumed()) ativos.remove(id)?.let(s)
                    else if (c.pressed) {
                        // os pontos intermediários contam: um deslize rápido não pula notas
                        for (h in c.historical) ativos[id]?.let { a -> m(a, h.position, size)?.let { ativos[id] = it } }
                        ativos[id]?.let { a -> m(a, c.position, size)?.let { ativos[id] = it } }
                        rastro.deixar(c.position)
                    }
                    c.consume()
                }
            } finally { ativos.values.forEach(s) }
        }
    }
}

/** Luz que fica no caminho dos dedos. */
private class Rastro(private val ins: Instrumento) {
    private val x = FloatArray(160); private val y = FloatArray(160); private val quando = FloatArray(160) { -9f }
    private var n = 0
    fun deixar(p: Offset) {
        val u = (n + x.size - 1) % x.size
        if (ins.tempo - quando[u] < 0.3f && kotlin.math.hypot(p.x - x[u], p.y - y[u]) < 9f) return
        x[n] = p.x; y[n] = p.y; quando[n] = ins.tempo; n = (n + 1) % x.size
    }
    fun desenhar(d: DrawScope, cor: Color) = with(d) {
        val agora = ins.tempo
        for (i in x.indices) {
            val v = 1f - (agora - quando[i]) / 0.55f
            if (v <= 0f || v > 1f) continue
            val r = 46.dp.toPx() * (1.25f - 0.6f * v)
            drawCircle(Brush.radialGradient(listOf(cor.copy(alpha = 0.16f * v), Color.Transparent), Offset(x[i], y[i]), r), r, Offset(x[i], y[i]), blendMode = BlendMode.Plus)
        }
    }
}

@Composable
fun Superficie(ins: Instrumento, modifier: Modifier, paisagem: Boolean, baixo: Boolean, expandido: Boolean, expandir: () -> Unit, abrirTom: () -> Unit) {
    Column(modifier, Arrangement.spacedBy(4.dp)) {
        val margem = if (androidx.compose.ui.platform.LocalConfiguration.current.screenWidthDp < 380) 8.dp else 12.dp
        val junto = paisagem && expandido // só aí cabe tudo numa linha
        val contexto: @Composable () -> Unit = { Contexto(ins, abrirTom) }
        Row(Modifier.fillMaxWidth().height(48.dp), Arrangement.spacedBy(8.dp), Alignment.CenterVertically) {
            Row(Modifier.clip(CircleShape).background(Cores.vidro)) {
                for (m in ins.modos) {
                    val ativo = ins.modo == m
                    Box(Modifier.height(48.dp).tocavel(aoTocar = { ins.mudarModo(m) }).padding(3.dp).clip(CircleShape)
                        .background(if (ativo) Cores.texto else Color.Transparent).fillMaxHeightCompat().padding(horizontal = margem), Alignment.Center) {
                        Texto(m.nome, tamanho = 14.sp, cor = if (ativo) Cores.fundo else Cores.texto, peso = FontWeight.SemiBold, linhas = 1)
                    }
                }
            }
            if (junto) Row(Modifier.weight(1f).horizontalScroll(rememberScrollState()), Arrangement.spacedBy(8.dp)) { contexto() }
            else Box(Modifier.weight(1f))
            BotaoIcone(if (expandido) Ico.Recolher else Ico.Abrir, if (expandido) "Mostrar o instrumento" else "Superfície em tela cheia", aoTocar = expandir)
        }
        if (!junto && ins.modo != Modo.Pads && (!baixo || expandido || ins.modo != Modo.Teclas)) Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()), Arrangement.spacedBy(8.dp)) { contexto() }
        val area = Modifier.weight(1f).fillMaxWidth().padding(top = 2.dp)
            .onGloballyPositioned { ins.superficieX = it.positionInRoot().x; ins.superficieLargura = it.size.width.toFloat() }
        when (ins.modo) {
            Modo.Teclas -> Teclas(ins, area)
            Modo.Escala -> Fitas(ins, area)
            Modo.Acordes -> Acordes(ins, area)
            Modo.Pads -> Pads(ins, area)
        }
    }
}

private fun Modifier.fillMaxHeightCompat() = this.height(42.dp)

@Composable
private fun Contexto(ins: Instrumento, abrirTom: () -> Unit) {
    when (ins.modo) {
        Modo.Teclas -> {
            Row(Modifier.clip(CircleShape).background(Cores.vidro), verticalAlignment = Alignment.CenterVertically) {
            BotaoIcone(Ico.Esquerda, "Uma oitava abaixo", fundo = Color.Transparent, cor = if (ins.oitava > 0) Cores.texto else Cores.suave.copy(alpha = 0.4f)) { if (ins.oitava > 0) { ins.soltarTudo(); ins.oitava-- } }
            Texto("Oitava", tamanho = 15.sp, peso = FontWeight.SemiBold)
            BotaoIcone(Ico.Direita, "Uma oitava acima", fundo = Color.Transparent, cor = if (ins.oitava < 2) Cores.texto else Cores.suave.copy(alpha = 0.4f)) { if (ins.oitava < 2) { ins.soltarTudo(); ins.oitava++ } }
            }
        }
        Modo.Escala, Modo.Acordes -> {
            Pilula("${NOTAS[ins.tom]} ${ESCALAS[ins.escala].nome.lowercase()}", false, ins.cor, aoTocar = abrirTom)
            if (ins.modo == Modo.Acordes) Pilula("7ª", ins.setima, ins.cor) { ins.mudarSetima(!ins.setima) }
        }
        Modo.Pads -> return
    }
    Pilula("Sustentar", ins.sustentar, ins.cor) { ins.mudarSustentar(!ins.sustentar) }
    if (ins.temInclinacao) Pilula("Inclinar", ins.inclinar, ins.cor) { ins.mudarInclinar(!ins.inclinar) }
}

// ---------------------------------------------------------------- teclas

private val BRANCAS = intArrayOf(0, 2, 4, 5, 7, 9, 11)
private val TEM_PRETA = booleanArrayOf(true, true, false, true, true, true, false)
private const val ALTURA_PRETA = 0.58f

/** Um ou dois teclados empilhados, do tamanho de dedos de verdade. */
private class Teclado(w: Float, h: Float, density: Float, oitava: Int) {
    val fileiras = if (h / density >= 160) 2 else 1
    val brancas = if (w / density >= 15 * 42) 15 else 8
    private val porFileira = if (brancas == 15) 24 else 12
    val altura = h / fileiras
    val largura = w / brancas
    /** Dó mais grave de cada fileira: a de baixo é a mais grave. Nunca passa da última tecla. */
    val inicio = IntArray(fileiras) { f ->
        val subida = if (brancas == 15) 12 else porFileira // no teclado largo as fileiras se cruzam no meio
        val maximo = (ULTIMA - PRIMEIRA - porFileira - subida * (fileiras - 1)).coerceAtLeast(0)
        PRIMEIRA + minOf(oitava * 12, maximo) + (fileiras - 1 - f) * subida
    }

    fun branca(f: Int, i: Int) = inicio[f] + 12 * (i / 7) + BRANCAS[i % 7]

    fun em(p: Offset): Pair<Int, Float>? {
        val f = (p.y / altura).toInt().coerceIn(0, fileiras - 1)
        val y = ((p.y - f * altura) / altura).coerceIn(0f, 1f)
        val i = (p.x / largura).toInt().coerceIn(0, brancas - 1)
        var nota = branca(f, i)
        var forca = y
        if (y < ALTURA_PRETA) {
            val dentro = p.x / largura - i
            if (dentro > 0.69f && TEM_PRETA[i % 7] && i < brancas - 1) { nota++; forca = y / ALTURA_PRETA }
            else if (dentro < 0.31f && i > 0 && TEM_PRETA[(i - 1) % 7]) { nota--; forca = y / ALTURA_PRETA }
        }
        return if (nota in PRIMEIRA..ULTIMA) nota to 0.35f + 0.65f * forca else null
    }
}

@Composable
private fun Teclas(ins: Instrumento, modifier: Modifier) {
    val rastro = remember { Rastro(ins) }
    val medidor = rememberTextMeasurer(32)
    val estilo = TextStyle(fontFamily = LocalLetras.current.corpo, fontWeight = FontWeight.SemiBold, fontSize = 13.sp)
    val density = LocalDensity.current.density
    fun teclado(s: IntSize) = Teclado(s.width.toFloat(), s.height.toFloat(), density, ins.oitava)
    Canvas(modifier.semantics { contentDescription = "Teclado" }.dedos(ins.oitava, rastro,
        tocar = { p, s -> teclado(s).em(p)?.let { (n, v) -> ins.tocar(n, v); n } ?: -1 },
        mover = { atual, p, s ->
            val novo = teclado(s).em(p)
            if (novo != null && novo.first != atual) { if (atual >= 0) ins.soltar(atual); ins.tocar(novo.first, novo.second); novo.first } else null
        },
        soltar = { if (it >= 0) ins.soltar(it) })) {
        ins.tempo
        val t = Teclado(size.width, size.height, density, ins.oitava)
        val vao = 1.5.dp.toPx()
        val raio = CornerRadius(9.dp.toPx())
        for (f in 0 until t.fileiras) {
            val y = f * t.altura + if (f > 0) 4.dp.toPx() else 0f
            val h = t.altura - if (f > 0) 4.dp.toPx() else 2.dp.toPx()
            for (i in 0 until t.brancas) {
                val n = t.branca(f, i)
                if (n > ULTIMA) continue
                val b = ins.brilho[n - PRIMEIRA]
                val x = i * t.largura
                ins.lugar[n - PRIMEIRA] = (x + t.largura / 2) / size.width
                drawRoundRect(Brush.verticalGradient(listOf(lerp(Color(0xFFC9C5BC), ins.cor, b), lerp(Color(0xFFF7F4EC), lerp(ins.cor, Color.White, 0.25f), b)), y, y + h),
                    Offset(x + vao, y), Size(t.largura - 2 * vao, h), raio)
                if (ins.acesa(n)) drawRoundRect(ins.cor, Offset(x + t.largura / 2 - 9.dp.toPx(), y + h * 0.68f), Size(18.dp.toPx(), 5.dp.toPx()), CornerRadius(3.dp.toPx()))
                if (BRANCAS[i % 7] == 0) {
                    val txt = medidor.measure("Dó ${n / 12 - 1}", estilo, maxLines = 1, softWrap = false)
                    drawText(txt, Color(0xB3101012), Offset(x + (t.largura - txt.size.width) / 2, y + h - txt.size.height - 8.dp.toPx()))
                }
            }
            clipRect(0f, y, size.width, y + h) { for (i in 0 until t.brancas - 1) if (TEM_PRETA[i % 7]) {
                val n = t.branca(f, i) + 1
                if (n > ULTIMA) continue
                val b = ins.brilho[n - PRIMEIRA]
                val w = t.largura * 0.62f
                val x = (i + 1) * t.largura - w / 2
                ins.lugar[n - PRIMEIRA] = (i + 1) * t.largura / size.width
                val hp = h * ALTURA_PRETA
                drawRoundRect(Color(0xFF0B0B0D), Offset(x - vao, y - raio.y), Size(w + 2 * vao, hp + raio.y + vao), raio)
                drawRoundRect(Brush.verticalGradient(listOf(lerp(Color(0xFF1B1B20), ins.cor, b), lerp(Color(0xFF34343C), ins.cor, b)), y, y + hp), Offset(x, y - raio.y), Size(w, hp + raio.y), raio)
                if (ins.acesa(n)) drawRoundRect(ins.cor, Offset(x + w / 2 - 6.dp.toPx(), y + hp - 14.dp.toPx()), Size(12.dp.toPx(), 5.dp.toPx()), CornerRadius(3.dp.toPx()))
            } }
        }
        rastro.desenhar(this, ins.cor)
    }
}

// ---------------------------------------------------------------- fitas da escala

private class Dedilhado(val fileira: Int, val nota: Int, val origemY: Float)

/** Só notas do tom: deslizar para os lados corre a escala; subir o dedo abre a modulação. */
@Composable
private fun Fitas(ins: Instrumento, modifier: Modifier) {
    val escala = ESCALAS[ins.escala]
    val rastro = remember { Rastro(ins) }
    val medidor = rememberTextMeasurer(64)
    val density = LocalDensity.current.density
    val estilo = TextStyle(fontFamily = LocalLetras.current.corpo, fontWeight = FontWeight.SemiBold, fontSize = 15.sp)
    val colunas = escala.graus.size + 1
    fun fileiras(h: Float) = minOf(if (h / density > 420) 3 else if (h / density > 150) 2 else 1, ((ULTIMA - PRIMEIRA - ins.tom) / 12).coerceAtLeast(1))
    fun nota(fileiras: Int, f: Int, c: Int): Int {
        val subir = if (fileiras == 1 && ins.tom == 0) 12 else 0
        return PRIMEIRA + subir + ins.tom + 12 * (fileiras - 1 - f) + (if (c == colunas - 1) 12 else escala.graus[c])
    }
    Canvas(modifier.semantics { contentDescription = "Fitas da escala de ${NOTAS[ins.tom]} ${escala.nome}" }.dedos(listOf(ins.tom, ins.escala), rastro,
        tocar = { p, s ->
            val fs = fileiras(s.height.toFloat()); val h = s.height / fs.toFloat()
            val f = (p.y / h).toInt().coerceIn(0, fs - 1)
            val n = nota(fs, f, (p.x * colunas / s.width).toInt().coerceIn(0, colunas - 1))
            ins.tocar(n, 0.45f + 0.5f * ((p.y - f * h) / h))
            Dedilhado(f, n, p.y)
        },
        mover = { d, p, s ->
            val n = nota(fileiras(s.height.toFloat()), d.fileira, (p.x * colunas / s.width).toInt().coerceIn(0, colunas - 1))
            if (!ins.inclinar) ins.modular((d.origemY - p.y - 14 * density) / (110 * density))
            if (n != d.nota) { ins.soltar(d.nota); ins.tocar(n, 0.7f); Dedilhado(d.fileira, n, d.origemY) } else null
        },
        soltar = { ins.soltar(it.nota); if (!ins.inclinar) ins.modular(0f) })) {
        ins.tempo
        val fs = fileiras(size.height)
        val vao = 3.dp.toPx()
        val h = size.height / fs
        val w = size.width / colunas
        for (f in 0 until fs) for (c in 0 until colunas) {
            val n = nota(fs, f, c)
            val b = ins.brilho[n - PRIMEIRA]
            val tonica = (n - ins.tom) % 12 == 0
            ins.lugar[n - PRIMEIRA] = (c + 0.5f) / colunas
            val cor = ins.cor.gama(c / (colunas - 1f))
            val base = cor.copy(alpha = if (tonica) 0.95f else 0.5f)
            val topo = Offset(c * w + vao / 2, f * h + vao / 2)
            val tam = Size(w - vao, h - vao)
            drawRoundRect(Brush.verticalGradient(listOf(base.copy(alpha = base.alpha * 0.4f), base), topo.y, topo.y + tam.height), topo, tam, CornerRadius(14.dp.toPx()))
            if (b > 0.01f) drawRoundRect(Brush.verticalGradient(listOf(cor.copy(alpha = b * 0.6f), Color.White.copy(alpha = b * 0.85f)), topo.y, topo.y + tam.height), topo, tam, CornerRadius(14.dp.toPx()))
            val txt = medidor.measure(nomeNoTom(n, ins.tom, escala), estilo, maxLines = 1, softWrap = false)
            drawText(txt, if (b > 0.5f || (tonica && cor.claridade() > 0.45f)) Cores.fundo else Cores.texto, Offset(topo.x + (tam.width - txt.size.width) / 2, topo.y + tam.height - txt.size.height - 12.dp.toPx()))
        }
        rastro.desenhar(this, ins.cor)
    }
}

/** O sintetizador acende teclas para mostrar passos, padrões ou a escala. */
private fun Instrumento.acesa(nota: Int) = nota - PRIMEIRA < 32 && luzesDasTeclas ushr (nota - PRIMEIRA) and 1 == 1

fun Color.claridade() = 0.3f * red + 0.59f * green + 0.11f * blue

// ---------------------------------------------------------------- acordes

private class Batida(val acorde: Int, val soltar: () -> Unit)

/** Um toque, um acorde do tom. O oitavo quadro é o primeiro acorde uma oitava acima, para resolver. */
@Composable
private fun Acordes(ins: Instrumento, modifier: Modifier) {
    val escala = ESCALAS[ins.escala]
    val acordes = remember(ins.tom, ins.escala, ins.setima) {
        acordesDoTom(ins.tom, escala, ins.setima).let { l -> l + l[0].let { a -> Acorde(a.cifra, a.grau, a.notas.map { if (it + 12 <= ULTIMA) it + 12 else it }.distinct().toIntArray()) } }
    }
    val rastro = remember { Rastro(ins) }
    val medidor = rememberTextMeasurer(64)
    val letras = LocalLetras.current
    val batidas = remember(acordes) { FloatArray(8) { -9f } }
    var pressionados by remember(acordes) { mutableIntStateOf(0) }
    fun em(p: Offset, s: IntSize): Pair<Int, Float> {
        val colunas = if (s.width > s.height * 2.6f) 8 else 4
        val linhas = 8 / colunas
        val h = s.height / linhas.toFloat()
        val l = (p.y / h).toInt().coerceIn(0, linhas - 1)
        return (l * colunas + (p.x * colunas / s.width).toInt().coerceIn(0, colunas - 1)) to 0.4f + 0.55f * ((p.y - l * h) / h).coerceIn(0f, 1f)
    }
    val view = LocalView.current
    fun bater(i: Int, v: Float): Batida { batidas[i] = ins.tempo; pressionados = pressionados or (1 shl i); view.estalo(); return Batida(i, ins.tocarAcorde(acordes[i], v)) }
    fun largar(b: Batida) { b.soltar(); pressionados = pressionados and (1 shl b.acorde).inv() }
    Canvas(modifier.semantics { contentDescription = "Acordes de ${NOTAS[ins.tom]} ${escala.nome}" }.dedos(acordes, rastro,
        tocar = { p, s -> em(p, s).let { (i, v) -> bater(i, v) } },
        mover = { b, p, s -> em(p, s).let { (i, v) -> if (i != b.acorde) { largar(b); bater(i, v) } else null } },
        soltar = ::largar)) {
        ins.tempo
        val colunas = if (size.width > size.height * 2.6f) 8 else 4
        val w = size.width / colunas; val h = size.height / (8 / colunas)
        val vao = 5.dp.toPx()
        for (n in ins.lugar.indices) ins.lugar[n] = 0.06f + 0.88f * n / 36f
        for (i in 0 until 8) {
            val topo = Offset(i % colunas * w + vao / 2, i / colunas * h + vao / 2)
            val tam = Size(w - vao, h - vao)
            val preso = pressionados ushr i and 1 == 1
            val b = if (preso) 1f else (1f - (ins.tempo - batidas[i]) / 0.6f).coerceIn(0f, 1f) * 0.7f
            val lar = i % 7 == 0
            val cor = ins.cor.gama(i / 7f)
            drawRoundRect(Brush.linearGradient(listOf(lerp(cor, Color.White, 0.6f * b).copy(alpha = (if (lar) 0.95f else 0.62f) * (1 - b) + b), cor.gama(0.3f).copy(alpha = (if (lar) 0.7f else 0.34f) * (1 - b) + b * 0.9f)),
                topo, topo + Offset(tam.width, tam.height)), topo, tam, CornerRadius(20.dp.toPx()))
            val escuro = b > 0.5f || (lar && cor.claridade() > 0.45f)
            val cabe = tam.width - 16.dp.toPx()
            var estilo = TextStyle(fontFamily = letras.titulo, fontWeight = FontWeight.Bold, fontSize = 26.sp)
            var cifra = medidor.measure(acordes[i].cifra, estilo, maxLines = 1, softWrap = false)
            if (cifra.size.width > cabe) { estilo = estilo.copy(fontSize = 26.sp * (cabe / cifra.size.width)); cifra = medidor.measure(acordes[i].cifra, estilo, maxLines = 1, softWrap = false) }
            drawText(cifra, if (escuro) Cores.fundo else Cores.texto, topo + Offset((tam.width - cifra.size.width) / 2, (tam.height - cifra.size.height) / 2))
            val grau = medidor.measure(acordes[i].grau, TextStyle(fontFamily = letras.corpo, fontWeight = FontWeight.SemiBold, fontSize = 13.sp))
            drawText(grau, (if (escuro) Cores.fundo else Cores.texto).copy(alpha = 0.75f), topo + Offset(tam.width - grau.size.width - 12.dp.toPx(), 10.dp.toPx()))
        }
        rastro.desenhar(this, ins.cor)
    }
}

// ---------------------------------------------------------------- pads

@Composable
private fun Pads(ins: Instrumento, modifier: Modifier) {
    val rastro = remember { Rastro(ins) }
    val medidor = rememberTextMeasurer(32)
    val estilo = TextStyle(fontFamily = LocalLetras.current.corpo, fontWeight = FontWeight.SemiBold, fontSize = 13.sp)
    val view = LocalView.current
    // como no SMK-37: duas fileiras de oito, pads 1 a 8 em cima
    fun em(p: Offset, s: IntSize) = (p.y * 2 / s.height).toInt().coerceIn(0, 1) * 8 + (p.x * 8 / s.width).toInt().coerceIn(0, 7)
    Canvas(modifier.semantics { contentDescription = "Dezesseis pads" }.dedos(Unit, rastro,
        tocar = { p, s -> em(p, s).also { ins.tocarPad(it, 0.85f); view.estalo() } },
        mover = { _, _, _ -> null },
        soltar = { Motor.controle(Motor.PAD, it, 0f) })) {
        ins.tempo; ins.versao
        val w = size.width / 8; val h = size.height / 2
        val vao = 6.dp.toPx()
        for (i in 0 until 16) {
            val topo = Offset(i % 8 * w + vao / 2, i / 8 * h + vao / 2)
            val tam = Size(w - vao, h - vao)
            val led = Color(0xFF000000.toInt() or ins.estado[7 + i])
            val forca = maxOf(led.red, led.green, led.blue)
            val cor = if (forca > 0.04f) lerp(Color(led.red / forca, led.green / forca, led.blue / forca), Color.White, 0.08f) else Color.White
            val b = ins.brilhoPad[i]
            val a = if (forca > 0.04f) 0.35f + 0.5f * forca else 0.1f
            drawRoundRect(Brush.radialGradient(listOf(lerp(cor, Color.White, b * 0.6f).copy(alpha = (a + 0.6f * b).coerceAtMost(1f)), cor.copy(alpha = a * 0.45f + 0.5f * b)),
                topo + Offset(tam.width / 2, tam.height / 2), tam.maxDimension * 0.75f), topo, tam, CornerRadius(16.dp.toPx()))
            drawText(medidor.measure("${i + 1}", estilo), Cores.texto.copy(alpha = 0.8f), topo + Offset(10.dp.toPx(), 7.dp.toPx()))
        }
        rastro.desenhar(this, ins.cor)
    }
}
