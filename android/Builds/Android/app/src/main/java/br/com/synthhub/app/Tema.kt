package br.com.synthhub.app

import android.content.res.AssetManager
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.LocalTextStyle
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.onClick
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.TextUnit
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.em
import androidx.compose.ui.unit.sp

object Cores {
    val fundo = Color(0xFF0B0B0D)
    val folha = Color(0xFF16161A)
    val texto = Color(0xFFF4F1EA)
    val suave = Color(0xFFB4B0A8)
    val vidro = Color(0x17FFFFFF)
    val vidroForte = Color(0x2BFFFFFF)
}

/** A mesma cor, andando no círculo de cores: dá variação de luz sem sair do clima do instrumento. */
fun Color.matiz(graus: Float, saturacao: Float = 1f): Color {
    val hsv = FloatArray(3)
    android.graphics.Color.colorToHSV(toArgb(), hsv)
    hsv[0] = (hsv[0] + graus + 360f) % 360f
    hsv[1] = (hsv[1] * saturacao).coerceIn(0f, 1f)
    return Color(android.graphics.Color.HSVToColor((alpha * 255).toInt(), hsv))
}

/** Degradê do instrumento: de 0 (a cor dele) a 1. Quentes caminham para o magenta; frias, para o violeta. */
fun Color.gama(f: Float): Color {
    val hsv = FloatArray(3)
    android.graphics.Color.colorToHSV(toArgb(), hsv)
    val quente = hsv[0] < 80f || hsv[0] > 300f
    return matiz(if (quente) -78f * f else 72f * f, 1f + 0.12f * f)
}

class Letras(assets: AssetManager) {
    val titulo = FontFamily(Font("fonts/SpaceGrotesk-500.ttf", assets, FontWeight.Medium),
        Font("fonts/SpaceGrotesk-700.ttf", assets, FontWeight.Bold))
    val corpo = FontFamily(Font("fonts/Inter-400.ttf", assets, FontWeight.Normal),
        Font("fonts/Inter-500.ttf", assets, FontWeight.Medium), Font("fonts/Inter-600.ttf", assets, FontWeight.SemiBold))
}

val LocalLetras = staticCompositionLocalOf<Letras> { error("sem letras") }

@Composable
fun Titulo(t: String, tamanho: TextUnit, modifier: Modifier = Modifier, cor: Color = Cores.texto, linhas: Int = 1) =
    Text(t, modifier, cor, style = TextStyle(fontFamily = LocalLetras.current.titulo, fontWeight = FontWeight.Bold,
        fontSize = tamanho, lineHeight = 1.05.em, letterSpacing = (-0.02).em),
        maxLines = linhas, overflow = TextOverflow.Ellipsis)

@Composable
fun Texto(t: String, modifier: Modifier = Modifier, tamanho: TextUnit = 15.sp, cor: Color = Cores.texto,
          peso: FontWeight = FontWeight.Medium, linhas: Int = Int.MAX_VALUE, alinhar: TextAlign? = null) =
    Text(t, modifier, cor, fontSize = tamanho, fontWeight = peso, maxLines = linhas, textAlign = alinhar,
        overflow = TextOverflow.Ellipsis, lineHeight = 1.35.em,
        style = LocalTextStyle.current.copy(fontFamily = LocalLetras.current.corpo))

/** Toque com resposta física: afunda sob o dedo e dá um estalo. */
@Composable
fun Modifier.tocavel(descricao: String? = null, aoSegurar: ((Boolean) -> Unit)? = null, aoTocar: () -> Unit): Modifier {
    val view = LocalView.current
    var apertado by remember { mutableStateOf(false) }
    val toque by rememberUpdatedState(aoTocar)
    val segurar by rememberUpdatedState(aoSegurar)
    return this
        .graphicsLayer { val e = if (apertado) 0.95f else 1f; scaleX = e; scaleY = e; alpha = if (apertado) 0.8f else 1f }
        .semantics(mergeDescendants = true) {
            role = Role.Button
            if (descricao != null) contentDescription = descricao
            onClick { toque(); true }
        }
        .pointerInput(aoSegurar != null) {
            var segurando = false
            detectTapGestures(
                onPress = {
                    apertado = true
                    tryAwaitRelease()
                    apertado = false
                    if (segurando) { segurando = false; segurar?.invoke(false) }
                },
                onLongPress = if (aoSegurar == null) null else { _ ->
                    segurando = true; view.estalo(forte = true); segurar?.invoke(true)
                },
                onTap = { p -> // um arraste rápido pode chegar sem os pontos do meio: só vale se terminou no botão
                    if (p.x in 0f..size.width.toFloat() && p.y in 0f..size.height.toFloat()) { view.estalo(); toque() }
                })
        }
}

fun android.view.View.estalo(forte: Boolean = false) {
    performHapticFeedback(if (forte) android.view.HapticFeedbackConstants.CONTEXT_CLICK
        else android.view.HapticFeedbackConstants.CLOCK_TICK)
}

enum class Ico { Grade, Ajustes, Tocar, Parar, Gravar, Abrir, Recolher, Esquerda, Direita, Estrela, EstrelaCheia, Fechar, Cabo, Lupa, Mais }

@Composable
fun Icone(i: Ico, cor: Color = Cores.texto, tamanho: Dp = 22.dp) = Canvas(Modifier.size(tamanho)) { desenhar(i, cor) }

@Composable
fun BotaoIcone(i: Ico, descricao: String, modifier: Modifier = Modifier, cor: Color = Cores.texto,
               fundo: Color = Cores.vidro, tamanho: Dp = 48.dp, aoTocar: () -> Unit) =
    Box(modifier.size(tamanho).tocavel(descricao, aoTocar = aoTocar).clip(CircleShape).background(fundo),
        Alignment.Center) { Icone(i, cor) }

private fun DrawScope.desenhar(i: Ico, cor: Color) {
    val s = size.minDimension
    val traco = Stroke(s * 0.09f, cap = StrokeCap.Round, join = androidx.compose.ui.graphics.StrokeJoin.Round)
    fun linha(x1: Float, y1: Float, x2: Float, y2: Float) =
        drawLine(cor, Offset(x1 * s, y1 * s), Offset(x2 * s, y2 * s), traco.width, StrokeCap.Round)
    fun caminho(fechado: Boolean, vararg p: Float) = Path().apply {
        moveTo(p[0] * s, p[1] * s)
        for (k in 2 until p.size step 2) lineTo(p[k] * s, p[k + 1] * s)
        if (fechado) close()
    }
    when (i) {
        Ico.Grade -> for (x in 0..1) for (y in 0..1)
            drawRoundRect(cor, Offset((0.1f + x * 0.45f) * s, (0.1f + y * 0.45f) * s), Size(s * 0.35f, s * 0.35f), CornerRadius(s * 0.1f))
        Ico.Ajustes -> {
            linha(0.08f, 0.3f, 0.92f, 0.3f); linha(0.08f, 0.7f, 0.92f, 0.7f)
            drawCircle(cor, s * 0.15f, Offset(s * 0.66f, s * 0.3f)); drawCircle(cor, s * 0.15f, Offset(s * 0.34f, s * 0.7f))
        }
        Ico.Tocar -> drawPath(caminho(true, 0.24f, 0.12f, 0.88f, 0.5f, 0.24f, 0.88f), cor)
        Ico.Parar -> drawRoundRect(cor, Offset(s * 0.18f, s * 0.18f), Size(s * 0.64f, s * 0.64f), CornerRadius(s * 0.1f))
        Ico.Gravar -> drawCircle(cor, s * 0.36f)
        Ico.Abrir -> { drawPath(caminho(false, 0.56f, 0.12f, 0.88f, 0.12f, 0.88f, 0.44f), cor, style = traco)
            drawPath(caminho(false, 0.44f, 0.88f, 0.12f, 0.88f, 0.12f, 0.56f), cor, style = traco) }
        Ico.Recolher -> { drawPath(caminho(false, 0.58f, 0.1f, 0.58f, 0.42f, 0.9f, 0.42f), cor, style = traco)
            drawPath(caminho(false, 0.42f, 0.9f, 0.42f, 0.58f, 0.1f, 0.58f), cor, style = traco) }
        Ico.Esquerda -> drawPath(caminho(false, 0.62f, 0.16f, 0.3f, 0.5f, 0.62f, 0.84f), cor, style = traco)
        Ico.Direita -> drawPath(caminho(false, 0.38f, 0.16f, 0.7f, 0.5f, 0.38f, 0.84f), cor, style = traco)
        Ico.Fechar -> { linha(0.18f, 0.18f, 0.82f, 0.82f); linha(0.82f, 0.18f, 0.18f, 0.82f) }
        Ico.Mais -> { linha(0.5f, 0.14f, 0.5f, 0.86f); linha(0.14f, 0.5f, 0.86f, 0.5f) }
        Ico.Lupa -> { drawCircle(cor, s * 0.3f, Offset(s * 0.42f, s * 0.42f), style = traco); linha(0.65f, 0.65f, 0.9f, 0.9f) }
        Ico.Cabo -> { // conector MIDI
            drawCircle(cor, s * 0.42f, style = traco)
            for (a in listOf(180f, 215f, 270f, 325f, 360f)) {
                val r = Math.toRadians(a.toDouble())
                drawCircle(cor, s * 0.055f, Offset(s * (0.5f + 0.24f * Math.cos(r).toFloat()), s * (0.56f + 0.24f * Math.sin(r).toFloat())))
            }
        }
        Ico.Estrela, Ico.EstrelaCheia -> {
            val p = Path()
            for (k in 0 until 10) {
                val r = if (k % 2 == 0) 0.44f else 0.19f
                val a = Math.toRadians(-90.0 + 36 * k)
                val x = s * (0.5f + r * Math.cos(a).toFloat()); val y = s * (0.52f + r * Math.sin(a).toFloat())
                if (k == 0) p.moveTo(x, y) else p.lineTo(x, y)
            }
            p.close()
            if (i == Ico.EstrelaCheia) drawPath(p, cor) else drawPath(p, cor, style = traco)
        }
    }
}
