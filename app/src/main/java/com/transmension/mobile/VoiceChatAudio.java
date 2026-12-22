package com.transmension.mobile;

import android.Manifest;
import android.content.Context;
import android.content.pm.PackageManager;
import android.media.AudioFormat;
import android.media.AudioRecord;
import android.media.AudioTrack;
import android.media.MediaRecorder;
import android.os.Build;
import android.media.AudioManager;

import java.lang.ref.WeakReference;
import java.util.Arrays;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.TimeUnit;

/** Android capture/playback bridge for the in-game push-to-talk voice chat. */
final class VoiceChatAudio {
    private static final int SAMPLE_RATE = 8000;
    private static final int FRAME_SAMPLES = 160;
    private static final int REQUEST_RECORD_AUDIO = 7341;
    private static final Object LOCK = new Object();
    private static final ArrayBlockingQueue<short[]> PLAYBACK_QUEUE = new ArrayBlockingQueue<>(10);

    private static volatile boolean pttDown;
    private static volatile boolean playbackRunning;
    private static Capture capture;
    private static Thread playbackThread;
    private static WeakReference<MainActivity> activityRef = new WeakReference<>(null);

    private VoiceChatAudio() {}

    static void beginPushToTalk(MainActivity activity) {
        activityRef = new WeakReference<>(activity);
        activity.runOnUiThread(() -> {
            pttDown = true;
            if (Build.VERSION.SDK_INT >= 23 && activity.checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
                activity.requestPermissions(new String[]{Manifest.permission.RECORD_AUDIO}, REQUEST_RECORD_AUDIO);
                return;
            }
            startCapture(activity);
        });
    }

    static void endPushToTalk(MainActivity activity) {
        activity.runOnUiThread(() -> {
            pttDown = false;
            stopCapture();
        });
    }

    static void onPermissionResult(MainActivity activity, int requestCode, int[] grantResults) {
        if (requestCode != REQUEST_RECORD_AUDIO) {
            return;
        }
        activityRef = new WeakReference<>(activity);
        // Do not hot-mic after the system permission dialog closes: require
        // the user to press and hold the PTT control again.
        pttDown = false;
        notifyNativePttCancelled();
    }

    private static void startCapture(MainActivity activity) {
        synchronized (LOCK) {
            if (!pttDown || (capture != null && capture.running)) {
                return;
            }
            final Capture state = new Capture();
            state.running = true;
            capture = state;
            state.thread = new Thread(() -> captureLoop(state), "PvZ-VoiceCapture");
            state.thread.start();
        }
    }

    private static void captureLoop(Capture state) {
        AudioRecord recorder = null;
        try {
            int minBytes = AudioRecord.getMinBufferSize(SAMPLE_RATE, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT);
            if (minBytes <= 0) {
                return;
            }
            int bufferBytes = Math.max(minBytes, FRAME_SAMPLES * 4);
            recorder = new AudioRecord(MediaRecorder.AudioSource.VOICE_COMMUNICATION, SAMPLE_RATE,
                    AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT, bufferBytes);
            if (recorder.getState() != AudioRecord.STATE_INITIALIZED) {
                recorder.release();
                recorder = new AudioRecord(MediaRecorder.AudioSource.MIC, SAMPLE_RATE,
                        AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT, bufferBytes);
            }
            if (recorder.getState() != AudioRecord.STATE_INITIALIZED) {
                return;
            }
            state.recorder = recorder;
            if (!state.running || !pttDown) {
                return;
            }
            recorder.startRecording();
            short[] frame = new short[FRAME_SAMPLES];
            int filled = 0;
            while (state.running && pttDown) {
                int count = recorder.read(frame, filled, frame.length - filled);
                if (count > 0) {
                    filled += count;
                    if (filled == FRAME_SAMPLES && pttDown) {
                        nativeOnPcmFrame(frame);
                        frame = new short[FRAME_SAMPLES];
                        filled = 0;
                    }
                } else if (count < 0) {
                    break;
                }
            }
        } catch (SecurityException | IllegalStateException | IllegalArgumentException ignored) {
            // Permission can be revoked while the activity is running.
        } finally {
            state.running = false;
            if (recorder != null) {
                try { recorder.stop(); } catch (IllegalStateException ignored) {}
                recorder.release();
            }
            MainActivity activity = activityRef.get();
            boolean restart;
            synchronized (LOCK) {
                if (capture == state) {
                    capture = null;
                }
                restart = pttDown;
            }
            // A quick press after releasing PTT may arrive before the prior
            // AudioRecord thread has completed its cleanup.
            if (restart && activity != null) {
                activity.runOnUiThread(() -> startCapture(activity));
            }
        }
    }

    private static void stopCapture() {
        Capture state;
        synchronized (LOCK) {
            state = capture;
            if (state != null) {
                state.running = false;
            }
        }
        if (state != null && state.recorder != null) {
            try { state.recorder.stop(); } catch (IllegalStateException ignored) {}
        }
        if (state != null && state.thread != null && state.thread != Thread.currentThread()) {
            try { state.thread.join(250); } catch (InterruptedException ignored) { Thread.currentThread().interrupt(); }
        }
    }

    static void enqueuePlayback(MainActivity activity, short[] samples) {
        if (samples == null || samples.length != FRAME_SAMPLES) {
            return;
        }
        activityRef = new WeakReference<>(activity);
        short[] copy = Arrays.copyOf(samples, samples.length);
        while (!PLAYBACK_QUEUE.offer(copy)) {
            PLAYBACK_QUEUE.poll(); // discard stale audio rather than build latency
        }
        synchronized (LOCK) {
            if (playbackThread == null || !playbackThread.isAlive()) {
                playbackRunning = true;
                playbackThread = new Thread(() -> playbackLoop(activity.getApplicationContext()), "PvZ-VoicePlayback");
                playbackThread.start();
            }
        }
    }

    private static void playbackLoop(Context context) {
        AudioTrack track = null;
        try {
            int minBytes = AudioTrack.getMinBufferSize(SAMPLE_RATE, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT);
            if (minBytes <= 0) {
                return;
            }
            track = new AudioTrack(AudioManager.STREAM_MUSIC, SAMPLE_RATE, AudioFormat.CHANNEL_OUT_MONO,
                    AudioFormat.ENCODING_PCM_16BIT, Math.max(minBytes, FRAME_SAMPLES * 4), AudioTrack.MODE_STREAM);
            if (track.getState() != AudioTrack.STATE_INITIALIZED) {
                return;
            }
            track.play();
            while (playbackRunning || !PLAYBACK_QUEUE.isEmpty()) {
                short[] frame = PLAYBACK_QUEUE.poll(100, TimeUnit.MILLISECONDS);
                if (frame != null) {
                    track.write(frame, 0, frame.length);
                }
            }
        } catch (InterruptedException ignored) {
            Thread.currentThread().interrupt();
        } catch (IllegalStateException | IllegalArgumentException ignored) {
            // Audio route was removed or the activity is shutting down.
        } finally {
            if (track != null) {
                try { track.stop(); } catch (IllegalStateException ignored) {}
                track.release();
            }
            synchronized (LOCK) {
                if (Thread.currentThread() == playbackThread) {
                    playbackThread = null;
                }
            }
        }
    }

    static void stopAll() {
        pttDown = false;
        stopCapture();
        notifyNativePttCancelled();
        playbackRunning = false;
        PLAYBACK_QUEUE.clear();
        synchronized (LOCK) {
            if (playbackThread != null) {
                playbackThread.interrupt();
            }
        }
    }

    private static void notifyNativePttCancelled() {
        try {
            nativeOnPttCancelled();
        } catch (UnsatisfiedLinkError ignored) {
            // The game library may not have been loaded during early shutdown.
        }
    }

    private static native void nativeOnPcmFrame(short[] samples);
    private static native void nativeOnPttCancelled();

    private static final class Capture {
        volatile boolean running;
        volatile AudioRecord recorder;
        Thread thread;
    }
}
