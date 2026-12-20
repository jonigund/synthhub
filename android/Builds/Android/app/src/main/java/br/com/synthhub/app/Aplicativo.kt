package br.com.synthhub.app

import android.app.Application
import com.rmsl.juce.Java
import java.io.File

class Aplicativo : Application() {
    override fun onCreate() {
        super.onCreate()
        Java.initialiseJUCE(this)
        instalarArquivos() // o motor lê perfis e rotas de uma pasta comum
        Motor.iniciar()
    }

    private fun instalarArquivos() {
        val prefs = getSharedPreferences("app", MODE_PRIVATE)
        if (prefs.getInt("arquivos", -1) == BuildConfig.VERSION_CODE) return
        val destino = File(filesDir, "assets")
        destino.deleteRecursively()
        for (pasta in listOf("profiles", "routing", "setlists")) copiar(pasta, File(destino, pasta))
        prefs.edit().putInt("arquivos", BuildConfig.VERSION_CODE).apply()
    }

    private fun copiar(origem: String, destino: File) {
        val itens = assets.list(origem).orEmpty()
        if (itens.isEmpty()) {
            destino.parentFile?.mkdirs()
            assets.open(origem).use { e -> destino.outputStream().use { e.copyTo(it) } }
            return
        }
        destino.mkdirs()
        for (i in itens) if (i != ".gitkeep") copiar("$origem/$i", File(destino, i))
    }
}
