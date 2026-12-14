package com.toniaudio.djaaay

import android.content.Context
import android.content.pm.PackageManager
import android.media.midi.MidiDevice
import android.media.midi.MidiDeviceInfo
import android.media.midi.MidiInputPort
import android.media.midi.MidiManager
import android.media.midi.MidiOutputPort
import android.media.midi.MidiReceiver
import android.os.Handler
import android.os.Looper

/**
 * Controller MIDI (es. M-Audio X-Session Pro, Zomo MC-1000) via USB: Android li vede da solo se sono
 * "class compliant". Si aprono tutti quelli che mandano messaggi e si usano insieme; ogni messaggio porta il nome
 * del suo controller. I messaggi arrivano sul thread dell'interfaccia.
 */
class MidiUsb(
    context: Context,
    private val messaggio: (MessaggioMidi) -> Unit,
    private val collegati: (List<String>) -> Unit,
) {
    private class Aperto(val nome: String) {
        var dispositivo: MidiDevice? = null
        var porta: MidiOutputPort? = null
        var ingresso: MidiInputPort? = null  // verso il controller: accende i LED
    }

    private val principale = Handler(Looper.getMainLooper())
    private val manager: MidiManager? =
        if (context.packageManager.hasSystemFeature(PackageManager.FEATURE_MIDI)) {
            context.getSystemService(Context.MIDI_SERVICE) as? MidiManager
        } else {
            null
        }
    private val aperti = LinkedHashMap<Int, Aperto>()  // per id del dispositivo

    private val callback = object : MidiManager.DeviceCallback() {
        override fun onDeviceAdded(device: MidiDeviceInfo) = apri(device)

        override fun onDeviceRemoved(device: MidiDeviceInfo) {
            aperti.remove(device.id)?.let { chiudi(it) }
            avvisa()
        }
    }

    @Suppress("DEPRECATION")  // getDevicesForTransport c'è solo da Android 13
    fun avvia() {
        val m = manager ?: return
        m.registerDeviceCallback(callback, principale)
        m.devices.forEach { apri(it) }
    }

    fun ferma() {
        manager?.unregisterDeviceCallback(callback)
        aperti.values.forEach { chiudi(it) }
        aperti.clear()
    }

    private fun apri(device: MidiDeviceInfo) {
        if (device.outputPortCount == 0 || device.id in aperti) return  // non manda niente (es. solo sintetizzatore)
        val m = manager ?: return
        // due controller uguali: il secondo si chiama "… (2)" così le assegnazioni non si confondono
        val base = nome(device)
        var nome = base
        var n = 2
        while (aperti.values.any { it.nome == nome }) nome = "$base (${n++})"
        val a = Aperto(nome)
        aperti[device.id] = a
        m.openDevice(device, { aperto ->
            if (aperto == null || aperti[device.id] !== a) {
                aperto?.close()
                if (aperti[device.id] === a) aperti.remove(device.id)
                return@openDevice
            }
            a.dispositivo = aperto
            // le porte si aprono in un thread a parte: passano dal servizio MIDI di Android, che può restare appeso
            // (es. la Flow 8 mentre il collegamento DIRETTO ha la scheda): sul thread dell'interfaccia era un blocco
            Thread {
                val p = try { aperto.openOutputPort(0) } catch (_: Exception) { null }  // da qui arrivano i messaggi
                val i = try { if (device.inputPortCount > 0) aperto.openInputPort(0) else null } catch (_: Exception) { null }
                principale.post {
                    if (aperti[device.id] !== a) {  // tolto nel frattempo: si chiude quello che si è aperto
                        chiudi(Aperto(nome).also { it.porta = p; it.ingresso = i })
                        return@post
                    }
                    a.porta = p
                    a.ingresso = i
                    val lettore = LettoreMidi(nome)
                    p?.connect(object : MidiReceiver() {
                        override fun onSend(msg: ByteArray, offset: Int, count: Int, timestamp: Long) {
                            // thread del MIDI: si legge qui e si passa all'interfaccia
                            lettore.leggi(msg, offset, count) { m -> principale.post { messaggio(m) } }
                        }
                    })
                    avvisa()
                }
            }.apply { isDaemon = true }.start()
        }, principale)
    }

    private fun avvisa() = collegati(aperti.values.filter { it.dispositivo != null }.map { it.nome })

    /** Manda un messaggio a un controller ("" = a tutti) per i LED. Senza porta verso il controller non fa niente. */
    fun invia(controller: String, messaggio: ByteArray) {
        for (a in aperti.values) {
            if (controller.isNotEmpty() && a.nome != controller) continue
            try {
                a.ingresso?.send(messaggio, 0, messaggio.size)
            } catch (_: Exception) {
            }
        }
    }

    // In un thread a parte: la chiusura passa dal servizio MIDI di Android e può restare appesa (es. il MIDI della
    // Flow 8 mentre il collegamento DIRETTO ha la scheda): sul thread dell'interfaccia era un blocco di 20 s.
    private fun chiudi(a: Aperto) {
        Thread {
            try {
                a.ingresso?.close()
                a.porta?.close()
                a.dispositivo?.close()
            } catch (_: Exception) {
            }
        }.apply { isDaemon = true }.start()
    }

    /** Nome leggibile, senza i caratteri che servono a salvare le assegnazioni (@ = ; , a capo). */
    private fun nome(d: MidiDeviceInfo): String {
        val p = d.properties
        val produttore = p.getString(MidiDeviceInfo.PROPERTY_MANUFACTURER)?.trim().orEmpty()
        val prodotto = p.getString(MidiDeviceInfo.PROPERTY_PRODUCT)?.trim()
            ?: p.getString(MidiDeviceInfo.PROPERTY_NAME)?.trim().orEmpty()
        return listOf(produttore, prodotto).filter { it.isNotEmpty() }.distinct().joinToString(" ")
            .filter { it >= ' ' && it !in "@=;," }.trim().ifEmpty { "Controller MIDI" }
    }
}
