package com.phnompenh.drive

import android.media.AudioAttributes
import android.media.MediaPlayer
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import com.phnompenh.drive.ui.DriveScreen
import com.phnompenh.drive.ui.theme.PhnomPenhDriveTheme

class MainActivity : ComponentActivity() {
    private var carRadioPlayer: MediaPlayer? = null
    private var radioWantActive = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        hideSystemBars()

        setContent {
            PhnomPenhDriveTheme {
                DriveScreen(
                    onRadioChanged = { active ->
                        setCarRadio(active)
                    }
                )
            }
        }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) hideSystemBars()
    }

    private fun hideSystemBars() {
        WindowCompat.setDecorFitsSystemWindows(window, false)
        val controller = WindowInsetsControllerCompat(window, window.decorView)
        controller.systemBarsBehavior =
            WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        controller.hide(WindowInsetsCompat.Type.systemBars())
    }

    fun setCarRadio(active: Boolean) {
        runOnUiThread {
            radioWantActive = active
            if (active) {
                try {
                    val existing = carRadioPlayer
                    if (existing == null) {
                        assets.openFd("khmer_radio.m4a").use { afd ->
                            val mp = MediaPlayer().apply {
                                setAudioAttributes(
                                    AudioAttributes.Builder()
                                        .setUsage(AudioAttributes.USAGE_GAME)
                                        .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                                        .build()
                                )
                                setDataSource(afd.fileDescriptor, afd.startOffset, afd.length)
                                isLooping = true
                                setVolume(0.85f, 0.85f)
                                prepare()
                                start()
                            }
                            carRadioPlayer = mp
                        }
                    } else if (!existing.isPlaying) {
                        existing.start()
                    }
                } catch (_: Exception) {
                }
            } else {
                val existing = carRadioPlayer
                if (existing != null && existing.isPlaying) {
                    try {
                        existing.pause()
                    } catch (_: Exception) {
                    }
                }
            }
        }
    }

    override fun onPause() {
        super.onPause()
        val existing = carRadioPlayer
        if (existing != null && existing.isPlaying) {
            try {
                existing.pause()
            } catch (_: Exception) {
            }
        }
    }

    override fun onResume() {
        super.onResume()
        val existing = carRadioPlayer
        if (radioWantActive && existing != null && !existing.isPlaying) {
            try {
                existing.start()
            } catch (_: Exception) {
            }
        }
    }

    override fun onDestroy() {
        carRadioPlayer?.let { mp ->
            try {
                mp.stop()
            } catch (_: Exception) {
            }
            try {
                mp.release()
            } catch (_: Exception) {
            }
        }
        carRadioPlayer = null
        super.onDestroy()
    }
}
