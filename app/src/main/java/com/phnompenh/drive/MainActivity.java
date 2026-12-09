package com.phnompenh.drive;

import android.content.res.AssetFileDescriptor;
import android.media.AudioAttributes;
import android.media.MediaPlayer;
import android.os.Build;

/**
 * NativeActivity entry point with lightweight MediaPlayer car radio
 * triggered from C++ via JNI when the player is driving a vehicle.
 */
public class MainActivity extends android.app.NativeActivity {
  private MediaPlayer carRadioPlayer = null;
  private boolean radioWantActive = false;

  public void setCarRadio(final boolean active) {
    runOnUiThread(new Runnable() {
      @Override
      public void run() {
        radioWantActive = active;
        if (active) {
          try {
            if (carRadioPlayer == null) {
              AssetFileDescriptor afd = getAssets().openFd("khmer_radio.m4a");
              try {
                MediaPlayer mp = new MediaPlayer();
                if (Build.VERSION.SDK_INT >= 21) {
                  mp.setAudioAttributes(new AudioAttributes.Builder()
                      .setUsage(AudioAttributes.USAGE_GAME)
                      .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                      .build());
                }
                mp.setDataSource(afd.getFileDescriptor(), afd.getStartOffset(), afd.getLength());
                mp.setLooping(true);
                mp.setVolume(0.85f, 0.85f);
                mp.prepare();
                mp.start();
                carRadioPlayer = mp;
              } finally {
                afd.close();
              }
            } else if (!carRadioPlayer.isPlaying()) {
              carRadioPlayer.start();
            }
          } catch (Exception ignored) {
          }
        } else {
          if (carRadioPlayer != null && carRadioPlayer.isPlaying()) {
            try {
              carRadioPlayer.pause();
            } catch (Exception ignored) {
            }
          }
        }
      }
    });
  }

  @Override
  protected void onPause() {
    super.onPause();
    if (carRadioPlayer != null && carRadioPlayer.isPlaying()) {
      try {
        carRadioPlayer.pause();
      } catch (Exception ignored) {
      }
    }
  }

  @Override
  protected void onResume() {
    super.onResume();
    if (radioWantActive && carRadioPlayer != null && !carRadioPlayer.isPlaying()) {
      try {
        carRadioPlayer.start();
      } catch (Exception ignored) {
      }
    }
  }

  @Override
  protected void onDestroy() {
    if (carRadioPlayer != null) {
      try {
        carRadioPlayer.stop();
      } catch (Exception ignored) {
      }
      try {
        carRadioPlayer.release();
      } catch (Exception ignored) {
      }
      carRadioPlayer = null;
    }
    super.onDestroy();
  }
}
