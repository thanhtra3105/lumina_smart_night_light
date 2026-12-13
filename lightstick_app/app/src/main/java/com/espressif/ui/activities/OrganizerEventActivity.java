package com.espressif.ui.activities;

import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

import androidx.appcompat.app.AppCompatActivity;
import androidx.core.widget.TextViewCompat;

import com.espressif.rainmaker.R;
import com.espressif.ui.widgets.HuePickerView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;

public class OrganizerEventActivity extends AppCompatActivity {

    private static final String MQTT_HOST = "broker.emqx.io";
    private static final int MQTT_PORT = 1883;
    private static final String MQTT_TOPIC = "lightstick/event/v1/broadcast";
    private static final int MAX_SEQ_COLORS = 8;

    private static final int[] QUICK_COLORS = {
            0xFFFF5252, 0xFFFFB74D, 0xFFFFEB3B, 0xFF4CAF50, 0xFF448AFF, 0xFFAB47BC
    };

    private TextView sceneSolid, sceneBreathe, sceneRainbow, scenePulse;
    private TextView tabSingle, tabSequence, txtColorCount, txtHue, btnAddColor, txtDuration, txtBroadcastStatus;
    private View btnBroadcast;
    private LinearLayout panelSequence, panelDuration, colorSequenceRow, swatchesOrganizer, previewColors;
    private HuePickerView huePicker;
    private SeekBar seekDuration;

    private int selectedScene = 0;
    private boolean isSequenceMode = true;
    private int selectedColor = 0xFF448AFF;
    private int durationSec = 5;
    private int eventRev = 1;
    private final ArrayList<Integer> sequenceColors = new ArrayList<>();

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_organizer_event);

        sequenceColors.add(0xFF448AFF);
        sequenceColors.add(0xFF4CE5F2);
        sequenceColors.add(0xFFA7F3F7);

        bindViews();
        setupListeners();
        renderAll();
    }

    private void bindViews() {
        sceneSolid = findViewById(R.id.sceneSolid);
        sceneBreathe = findViewById(R.id.sceneBreathe);
        sceneRainbow = findViewById(R.id.sceneRainbow);
        scenePulse = findViewById(R.id.scenePulse);

        tabSingle = findViewById(R.id.tabSingle);
        tabSequence = findViewById(R.id.tabSequence);
        txtColorCount = findViewById(R.id.txtColorCount);
        txtHue = findViewById(R.id.txtHue);
        btnAddColor = findViewById(R.id.btnAddColor);
        txtDuration = findViewById(R.id.txtDuration);
        btnBroadcast = findViewById(R.id.btnBroadcast);
        txtBroadcastStatus = findViewById(R.id.txtBroadcastStatus);

        panelSequence = findViewById(R.id.panelSequence);
        panelDuration = findViewById(R.id.panelDuration);
        colorSequenceRow = findViewById(R.id.colorSequenceRow);
        swatchesOrganizer = findViewById(R.id.swatchesOrganizer);
        previewColors = findViewById(R.id.previewColors);
        previewColors.setClipToOutline(true);

        huePicker = findViewById(R.id.huePicker);
        seekDuration = findViewById(R.id.seekDuration);
    }

    private void setupListeners() {
        ImageView btnBack = findViewById(R.id.btnBack);
        btnBack.setOnClickListener(v -> finish());

        sceneSolid.setOnClickListener(v -> { selectedScene = 0; renderScenes(); });
        sceneBreathe.setOnClickListener(v -> { selectedScene = 1; renderScenes(); });
        sceneRainbow.setOnClickListener(v -> { selectedScene = 2; renderScenes(); });
        scenePulse.setOnClickListener(v -> { selectedScene = 3; renderScenes(); });

        tabSingle.setOnClickListener(v -> { isSequenceMode = false; renderModeTabs(); });
        tabSequence.setOnClickListener(v -> { isSequenceMode = true; renderModeTabs(); });

        huePicker.setOnHueChanged(new HuePickerView.HueChangedListener() {
            @Override
            public void onChange(int hue) {
                txtHue.setText(hue + "°");
                selectedColor = Color.HSVToColor(new float[]{hue, 1f, 1f});
                renderSwatches();
                renderPreviewBar();
            }

            @Override
            public void onCommit(int hue) {}
        });

        btnAddColor.setOnClickListener(v -> {
            if (sequenceColors.size() >= MAX_SEQ_COLORS) {
                Toast.makeText(this, "Maximum 8 colors in sequence", Toast.LENGTH_SHORT).show();
                return;
            }
            sequenceColors.add(selectedColor);
            renderSequenceRow();
            renderPreviewBar();
        });

        seekDuration.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar seekBar, int p, boolean fromUser) {
                durationSec = p + 1;
                txtDuration.setText(durationSec + " s");
            }
            @Override public void onStartTrackingTouch(SeekBar seekBar) {}
            @Override public void onStopTrackingTouch(SeekBar seekBar) {}
        });

        btnBroadcast.setOnClickListener(v -> publishEventPacket());
    }

    private void renderAll() {
        renderScenes();
        renderModeTabs();
        renderSwatches();
        renderSequenceRow();
        renderPreviewBar();
    }

    private void renderScenes() {
        styleScene(sceneSolid, selectedScene == 0);
        styleScene(sceneBreathe, selectedScene == 1);
        styleScene(sceneRainbow, selectedScene == 2);
        styleScene(scenePulse, selectedScene == 3);
    }

    private void styleScene(TextView tv, boolean active) {
        int col = active ? Color.WHITE : getResources().getColor(R.color.ink);
        tv.setBackgroundResource(active ? R.drawable.bg_brand_gradient : R.drawable.bg_outline);
        tv.setTextColor(col);
        TextViewCompat.setCompoundDrawableTintList(tv, ColorStateList.valueOf(col));
    }

    private void renderModeTabs() {
        if (isSequenceMode) {
            tabSequence.setBackgroundResource(R.drawable.bg_brand_gradient);
            tabSequence.setTextColor(Color.WHITE);
            tabSingle.setBackground(null);
            tabSingle.setTextColor(getResources().getColor(R.color.ink));
            panelSequence.setVisibility(View.VISIBLE);
            panelDuration.setVisibility(View.VISIBLE);
            btnAddColor.setVisibility(View.VISIBLE);
        } else {
            tabSingle.setBackgroundResource(R.drawable.bg_brand_gradient);
            tabSingle.setTextColor(Color.WHITE);
            tabSequence.setBackground(null);
            tabSequence.setTextColor(getResources().getColor(R.color.ink));
            panelSequence.setVisibility(View.GONE);
            panelDuration.setVisibility(View.GONE);
            btnAddColor.setVisibility(View.GONE);
        }
        renderPreviewBar();
    }

    private void renderSwatches() {
        swatchesOrganizer.removeAllViews();
        float d = getResources().getDisplayMetrics().density;
        for (int col : QUICK_COLORS) {
            FrameLayout slot = new FrameLayout(this);
            swatchesOrganizer.addView(slot, new LinearLayout.LayoutParams(0, Math.round(45 * d), 1f));

            View dot = new View(this);
            boolean sel = (col == selectedColor);
            GradientDrawable gd = new GradientDrawable();
            gd.setShape(GradientDrawable.OVAL);
            gd.setColor(col);
            gd.setStroke(Math.round((sel ? 3 : 1) * d), sel ? Color.WHITE : 0x33000000);
            dot.setBackground(gd);
            if (sel) dot.setElevation(4 * d);
            slot.addView(dot, new FrameLayout.LayoutParams(Math.round(35 * d), Math.round(35 * d), Gravity.CENTER));

            slot.setOnClickListener(v -> {
                selectedColor = col;
                float[] hsv = new float[3];
                Color.colorToHSV(col, hsv);
                int h = Math.round(hsv[0]);
                huePicker.setHue(h);
                txtHue.setText(h + "°");
                renderSwatches();
                renderPreviewBar();
            });
        }
    }

    private void renderSequenceRow() {
        colorSequenceRow.removeAllViews();
        txtColorCount.setText(sequenceColors.size() + " / " + MAX_SEQ_COLORS);
        float d = getResources().getDisplayMetrics().density;
        for (int i = 0; i < sequenceColors.size(); i++) {
            final int idx = i;
            View dot = new View(this);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(Math.round(34 * d), Math.round(34 * d));
            lp.setMarginEnd(Math.round(10 * d));
            dot.setLayoutParams(lp);
            GradientDrawable gd = new GradientDrawable();
            gd.setShape(GradientDrawable.OVAL);
            gd.setColor(sequenceColors.get(i));
            gd.setStroke(Math.round(2 * d), Color.WHITE);
            dot.setBackground(gd);
            dot.setElevation(2 * d);
            dot.setOnClickListener(v -> {
                sequenceColors.remove(idx);
                renderSequenceRow();
                renderPreviewBar();
            });
            colorSequenceRow.addView(dot);
        }
    }

    private void renderPreviewBar() {
        previewColors.removeAllViews();
        if (!isSequenceMode || sequenceColors.isEmpty()) {
            View bar = new View(this);
            bar.setBackgroundColor(selectedColor);
            previewColors.addView(bar, new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.MATCH_PARENT));
        } else {
            for (int col : sequenceColors) {
                View seg = new View(this);
                seg.setBackgroundColor(col);
                previewColors.addView(seg, new LinearLayout.LayoutParams(0,
                        LinearLayout.LayoutParams.MATCH_PARENT, 1f));
            }
        }
    }

    private void publishEventPacket() {
        eventRev++;
        final JSONObject payload = new JSONObject();
        final int count;
        try {
            payload.put("rev", eventRev);
            payload.put("scene", selectedScene);
            payload.put("interval_ms", durationSec * 1000);
            payload.put("start_epoch_ms", System.currentTimeMillis());
            JSONArray arr = new JSONArray();
            if (!isSequenceMode || sequenceColors.isEmpty()) {
                arr.put(toHex(selectedColor));
                count = 1;
            } else {
                for (int c : sequenceColors) arr.put(toHex(c));
                count = sequenceColors.size();
            }
            payload.put("colors", arr);
        } catch (Exception e) {
            return;
        }

        final String jsonStr = payload.toString();
        btnBroadcast.setEnabled(false);
        txtBroadcastStatus.setText("Broadcasting event #" + eventRev + "...");

        new Thread(() -> {
            try {
                mqttPublishRetained(MQTT_HOST, MQTT_PORT, MQTT_TOPIC, jsonStr);
                runOnUiThread(() -> {
                    btnBroadcast.setEnabled(true);
                    txtBroadcastStatus.setText("Broadcasted #" + eventRev + " (" + count + " colors, "
                            + durationSec + "s/color, scene=" + selectedScene + ")");
                });
            } catch (Exception ex) {
                runOnUiThread(() -> {
                    btnBroadcast.setEnabled(true);
                    txtBroadcastStatus.setText("MQTT Error: " + ex.getMessage());
                });
            }
        }).start();
    }

    private String toHex(int color) {
        return String.format("#%02X%02X%02X", Color.red(color), Color.green(color), Color.blue(color));
    }

    private void mqttPublishRetained(String host, int port, String topic, String message) throws Exception {
        try (Socket socket = new Socket()) {
            socket.connect(new InetSocketAddress(host, port), 5000);
            socket.setSoTimeout(5000);
            OutputStream out = socket.getOutputStream();
            InputStream in = socket.getInputStream();

            String clientId = "ls_org_" + (System.currentTimeMillis() % 100000);
            byte[] idBytes = clientId.getBytes(StandardCharsets.UTF_8);
            ByteArrayOutputStream vh = new ByteArrayOutputStream();
            vh.write(0x00); vh.write(0x04);
            vh.write('M'); vh.write('Q'); vh.write('T'); vh.write('T');
            vh.write(0x04);
            vh.write(0x02);
            vh.write(0x00); vh.write(0x1E);
            vh.write((idBytes.length >> 8) & 0xFF);
            vh.write(idBytes.length & 0xFF);
            vh.write(idBytes);

            byte[] vhBytes = vh.toByteArray();
            out.write(0x10);
            writeRemainingLength(out, vhBytes.length);
            out.write(vhBytes);
            out.flush();

            byte[] connack = new byte[4];
            if (in.read(connack) < 4 || connack[0] != 0x20 || connack[3] != 0x00) {
                throw new Exception("MQTT CONNACK failed");
            }

            byte[] topicBytes = topic.getBytes(StandardCharsets.UTF_8);
            byte[] msgBytes = message.getBytes(StandardCharsets.UTF_8);
            ByteArrayOutputStream pub = new ByteArrayOutputStream();
            pub.write((topicBytes.length >> 8) & 0xFF);
            pub.write(topicBytes.length & 0xFF);
            pub.write(topicBytes);
            pub.write(msgBytes);

            byte[] pubBytes = pub.toByteArray();
            out.write(0x31);
            writeRemainingLength(out, pubBytes.length);
            out.write(pubBytes);
            out.write(0xE0);
            out.write(0x00);
            out.flush();
        }
    }

    private void writeRemainingLength(OutputStream out, int len) throws Exception {
        do {
            int digit = len % 128;
            len /= 128;
            if (len > 0) digit |= 0x80;
            out.write(digit);
        } while (len > 0);
    }
}
