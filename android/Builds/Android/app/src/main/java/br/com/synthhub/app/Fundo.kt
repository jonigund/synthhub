package br.com.synthhub.app

import android.graphics.BitmapShader
import android.graphics.RuntimeShader
import android.graphics.Shader
import android.os.Build
import androidx.annotation.RequiresApi
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.BlendMode
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.FilterQuality
import androidx.compose.ui.graphics.ShaderBrush
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.CompositingStrategy
import androidx.compose.ui.graphics.TransformOrigin
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.scale
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.layout.layout
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.IntSize

/** Luz da sala: a tela do sintetizador ilumina o app inteiro e respira com o volume do som. */
private const val SALA = """
uniform float2 tam;
uniform float t;
uniform float nivel;
uniform float tela;
layout(color) uniform half4 cor;
layout(color) uniform half4 cor2;
uniform shader luz;
half4 main(float2 p) {
    float2 uv = p / tam;
    float2 q = uv;
    q.x += 0.09 * sin(uv.y * 4.0 + t * 0.31) + 0.05 * sin(uv.y * 9.0 - t * 0.23);
    q.y += 0.07 * sin(uv.x * 5.0 - t * 0.27) + 0.04 * cos(uv.x * 8.0 + t * 0.19);
    half3 daTela = luz.eval(clamp(q, 0.04, 0.96) * 16.0).rgb;
    float a = 0.5 + 0.5 * sin(q.x * 3.1 + q.y * 2.3 + t * 0.21);
    float b = 0.5 + 0.5 * sin(q.x * 2.0 - q.y * 4.1 - t * 0.17);
    half3 propria = mix(cor.rgb, cor2.rgb, half(b)) * half(0.16 + 0.95 * a * a * (0.4 + 0.6 * b));
    half3 c = mix(propria, daTela * 0.95 + mix(cor.rgb, cor2.rgb, half(b)) * half(0.12 + 0.5 * a * b), half(tela));
    float alto = smoothstep(1.05, 0.0, uv.y);
    c *= half((0.16 + 0.5 * alto) * (0.8 + 1.1 * nivel));
    float grao = fract(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453) - 0.5;
    return half4(half3(0.035, 0.034, 0.04) + c + half(grao * 0.012), 1.0);
}
"""

/** O fundo é só luz difusa: desenhado com 1/16 dos pontos e ampliado, para sobrar placa de vídeo em celular modesto. */
private const val REDUZ = 4

private fun Modifier.reduzido() = layout { medida, c ->
    val p = medida.measure(Constraints.fixed(c.maxWidth / REDUZ + 1, c.maxHeight / REDUZ + 1))
    layout(c.maxWidth, c.maxHeight) {
        p.placeWithLayer(0, 0) {
            transformOrigin = TransformOrigin(0f, 0f); scaleX = REDUZ.toFloat(); scaleY = REDUZ.toFloat()
            compositingStrategy = CompositingStrategy.Offscreen
        }
    }
}

@Composable
fun Fundo(ins: Instrumento) {
    val cor by animateColorAsState(ins.cor, tween(700), label = "cor")
    if (Build.VERSION.SDK_INT >= 33) {
        val sala = remember { Sala() }
        Canvas(Modifier.fillMaxSize().reduzido()) { sala.desenhar(this, ins, cor); feixes(ins, cor) }
    } else Canvas(Modifier.fillMaxSize().reduzido()) {
        ins.versao; ins.tempo
        drawRect(Cores.fundo)
        if (!ins.mundo.nativo) drawImage(ins.luz.asImageBitmap(), dstSize = IntSize(size.width.toInt(), size.height.toInt()),
            alpha = 0.28f + 0.3f * ins.nivel, filterQuality = FilterQuality.Low)
        drawRect(Brush.radialGradient(listOf(cor.copy(alpha = 0.34f + 0.3f * ins.nivel), Color.Transparent),
            Offset(size.width * (0.5f + 0.2f * kotlin.math.sin(ins.tempo * 0.3f)), size.height * 0.16f), size.maxDimension * 0.6f))
        drawRect(Brush.verticalGradient(listOf(Color.Transparent, Cores.fundo.copy(alpha = 0.8f))))
        feixes(ins, cor)
    }
}

/** Cada nota acende um feixe que sobe da tecla e atravessa o instrumento por trás do vidro. */
private fun DrawScope.feixes(ins: Instrumento, cor: Color) {
    val base = size.height * 0.72f
    for (i in ins.brilho.indices) {
        val b = ins.brilho[i]
        if (b < 0.02f) continue
        val x = (ins.superficieX + ins.superficieLargura * ins.lugar[i]) / REDUZ
        val tom = cor.gama(ins.lugar[i])
        for ((larg, forca) in FEIXE) {
            val r = larg * density / REDUZ * (0.7f + 0.3f * b)
            scale(1f, size.height * 0.62f / r, Offset(x, base)) {
                drawCircle(Brush.radialGradient(listOf(tom.copy(alpha = forca * b), tom.copy(alpha = forca * b * 0.35f), Color.Transparent), Offset(x, base), r),
                    r, Offset(x, base), blendMode = BlendMode.Plus)
            }
        }
    }
}
private val FEIXE = listOf(110f to 0.4f, 20f to 0.5f)

@RequiresApi(33)
private class Sala {
    private val sombra = RuntimeShader(SALA)
    private val pincel = ShaderBrush(sombra)
    private var versao = -1

    fun desenhar(d: DrawScope, ins: Instrumento, cor: Color) = with(d) {
        if (versao != ins.versao) {
            versao = ins.versao
            sombra.setInputShader("luz", BitmapShader(ins.luz, Shader.TileMode.CLAMP, Shader.TileMode.CLAMP)
                .apply { filterMode = BitmapShader.FILTER_MODE_LINEAR })
        }
        sombra.setFloatUniform("tam", size.width, size.height)
        sombra.setFloatUniform("t", ins.tempo % 10000f)
        sombra.setFloatUniform("nivel", ins.nivel)
        sombra.setFloatUniform("tela", if (ins.mundo.nativo) 0f else 1f)
        sombra.setColorUniform("cor", cor.toArgb())
        sombra.setColorUniform("cor2", cor.gama(0.6f).toArgb())
        drawRect(pincel)
    }
}

/** Amplia a tela de 240 pontos sem borrar nem serrilhar: pontos firmes com bordas suaves. */
private const val NITIDO = """
uniform shader img;
uniform float esc;
half4 main(float2 p) {
    float2 t = p / esc;
    float2 dentro = fract(t) - 0.5;
    float r = 0.5 - 0.5 / esc;
    float2 f = (dentro - clamp(dentro, -r, r)) * esc + 0.5;
    return img.eval(floor(t) + f);
}
"""

class Nitidez {
    private val sombra: Any? = if (Build.VERSION.SDK_INT >= 33) RuntimeShader(NITIDO) else null
    private val pincel = if (Build.VERSION.SDK_INT >= 33) ShaderBrush(sombra as RuntimeShader) else null
    private var versao = -1

    fun desenhar(d: DrawScope, ins: Instrumento) = with(d) {
        val v = ins.versao
        if (Build.VERSION.SDK_INT >= 33) {
            val s = sombra as RuntimeShader
            if (v != versao) {
                versao = v
                s.setInputShader("img", BitmapShader(ins.tela, Shader.TileMode.CLAMP, Shader.TileMode.CLAMP)
                    .apply { filterMode = BitmapShader.FILTER_MODE_LINEAR })
            }
            s.setFloatUniform("esc", size.width / 240f)
            drawRect(pincel!!)
        } else drawImage(ins.tela.asImageBitmap(), dstSize = IntSize(size.width.toInt(), size.height.toInt()),
            filterQuality = FilterQuality.Medium)
    }
}
