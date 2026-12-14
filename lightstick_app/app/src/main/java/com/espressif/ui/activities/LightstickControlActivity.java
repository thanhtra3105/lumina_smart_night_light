package com.espressif.ui.activities;

import android.content.Intent;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.PopupMenu;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.SeekBar;
import android.widget.TextView;

import androidx.appcompat.app.AppCompatActivity;
import androidx.appcompat.widget.SwitchCompat;
import androidx.core.widget.TextViewCompat;

import com.espressif.AppConstants;
import com.espressif.EspApplication;
import com.espressif.NetworkApiManager;
import com.espressif.cloudapi.ApiResponseListener;
import com.espressif.rainmaker.R;
import com.espressif.ui.models.Device;
import com.espressif.ui.models.EspNode;
import com.espressif.ui.models.Param;
import com.espressif.ui.widgets.HuePickerView;
import com.espressif.ui.widgets.LightstickPreviewView;
import com.google.gson.JsonObject;

public class LightstickControlActivity extends AppCompatActivity {

    private static final int POLL_INTERVAL_MS = 7000;
    private static final int[] QUICK_COLORS = {
            0xFFFF0000, 0xFFFF9500, 0xFFFFFF00, 0xFF00FF00, 0xFF007BFF, 0xFFAA00FF
    };

    private EspApplication espApp;
    private NetworkApiManager networkApiManager;
    private Device device;
    private Handler handler;
    private boolean isUpdatingUi = false;

    private TextView txtDeviceTitle, txtDeviceStatus, txtBatteryLevel, txtBrightness, txtHue, txtSaturation, txtRssi, txtProximitySaturation;
    private TextView modeEvent, modeProximity, modeManual, modeMusic;
    private LightstickPreviewView stickPreview;
    private SwitchCompat switchPower, switchProximity, switchShake;
    private SeekBar seekBrightness, seekSaturation, seekRssi, seekProximitySaturation;
    private LinearLayout panelManual, panelProximity, panelEvent, panelMusic, swatchesManual, swatchesProximity;
    private RadioGroup groupEffect;
    private RadioButton effectStatic;
    private HuePickerView huePickerManual, huePickerProximity;

    private String currentMode = "MANUAL";
    private String currentEffect = "STATIC";
    private int currentHue = 180;
    private int currentSat = 100;
    private int currentColor = 0xFF00FFFF;
    private boolean currentPower = true;
    private long lastUserActionMs = 0;
    private static final long USER_ACTION_LOCK_MS = 2500;

    private final Runnable pollRunnable = new Runnable() {
        @Override
        public void run() {
            fetchLatestParams();
            handler.postDelayed(this, POLL_INTERVAL_MS);
        }
    };

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_lightstick_control);

        espApp = (EspApplication) getApplicationContext();
        networkApiManager = new NetworkApiManager(getApplicationContext());
        handler = new Handler(Looper.getMainLooper());

        device = getIntent().getParcelableExtra(AppConstants.KEY_ESP_DEVICE);
        if (device == null) {
            finish();
            return;
        }

        bindViews();
        txtDeviceTitle.setText(device.getUserVisibleName() != null ? device.getUserVisibleName() : "Lightstick");
        setupListeners();
        refreshFromDeviceModel();
    }

    @Override
    protected void onResume() {
        super.onResume();
        handler.post(pollRunnable);
    }

    @Override
    protected void onPause() {
        super.onPause();
        handler.removeCallbacks(pollRunnable);
    }

    private void bindViews() {
        txtDeviceTitle = findViewById(R.id.txtDeviceTitle);
        txtDeviceStatus = findViewById(R.id.txtDeviceStatus);
        txtBatteryLevel = findViewById(R.id.txtBatteryLevel);
        txtBrightness = findViewById(R.id.txtBrightness);
        txtHue = findViewById(R.id.txtHue);
        txtSaturation = findViewById(R.id.txtSaturation);
        txtRssi = findViewById(R.id.txtRssi);
        txtProximitySaturation = findViewById(R.id.txtProximitySaturation);

        modeEvent = findViewById(R.id.modeEvent);
        modeProximity = findViewById(R.id.modeProximity);
        modeManual = findViewById(R.id.modeManual);
        modeMusic = findViewById(R.id.modeMusic);

        stickPreview = findViewById(R.id.stickPreview);
        switchPower = findViewById(R.id.switchPower);
        switchProximity = findViewById(R.id.switchProximity);
        switchShake = findViewById(R.id.switchShake);
        seekBrightness = findViewById(R.id.seekBrightness);
        seekSaturation = findViewById(R.id.seekSaturation);
        seekRssi = findViewById(R.id.seekRssi);
        seekProximitySaturation = findViewById(R.id.seekProximitySaturation);

        panelManual = findViewById(R.id.panelManual);
        panelProximity = findViewById(R.id.panelProximity);
        panelEvent = findViewById(R.id.panelEvent);
        panelMusic = findViewById(R.id.panelMusic);
        swatchesManual = findViewById(R.id.swatchesManual);
        swatchesProximity = findViewById(R.id.swatchesProximity);

        groupEffect = findViewById(R.id.groupEffect);
        effectStatic = findViewById(R.id.effectStatic);
        huePickerManual = findViewById(R.id.huePickerManual);
        huePickerProximity = findViewById(R.id.huePickerProximity);
    }

    private void setupListeners() {
        ImageView btnBack = findViewById(R.id.btnBack);
        btnBack.setOnClickListener(v -> finish());

        ImageView btnMore = findViewById(R.id.btnMore);
        btnMore.setOnClickListener(v -> {
            PopupMenu popup = new PopupMenu(this, v);
            popup.getMenu().add(0, 1, 0, "Device Info (OTA / Share)");
            popup.getMenu().add(0, 2, 1, "Raw Parameters");
            popup.setOnMenuItemClickListener(item -> {
                if (item.getItemId() == 1) {
                    Intent i = new Intent(this, NodeDetailsActivity.class);
                    i.putExtra(AppConstants.KEY_NODE_ID, device.getNodeId());
                    startActivity(i);
                } else {
                    Intent i = new Intent(this, EspDeviceActivity.class);
                    i.putExtra(AppConstants.KEY_ESP_DEVICE, device);
                    startActivity(i);
                }
                return true;
            });
            popup.show();
        });

        switchPower.setOnCheckedChangeListener((b, checked) -> {
            currentPower = checked;
            stickPreview.setPreview(currentColor, currentPower);
            if (!isUpdatingUi) sendSingleParam("Power", checked);
        });

        seekBrightness.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar seekBar, int p, boolean fromUser) {
                txtBrightness.setText(p + "%");
            }
            @Override public void onStartTrackingTouch(SeekBar seekBar) {}
            @Override
            public void onStopTrackingTouch(SeekBar seekBar) {
                sendSingleParam("Brightness", seekBar.getProgress());
            }
        });

        modeEvent.setOnClickListener(v -> sendSingleParam("control_mode", "EVENT"));
        modeProximity.setOnClickListener(v -> sendSingleParam("control_mode", "PROXIMITY"));
        modeManual.setOnClickListener(v -> sendSingleParam("control_mode", "MANUAL"));
        modeMusic.setOnClickListener(v -> sendSingleParam("control_mode", "MUSIC"));

        groupEffect.setOnCheckedChangeListener((group, checkedId) -> {
            if (isUpdatingUi) return;
            sendSingleParam("manual_effect", "STATIC");
        });

        HuePickerView.HueChangedListener hueListener = new HuePickerView.HueChangedListener() {
            @Override
            public void onChange(int hue) {
                currentHue = hue;
                txtHue.setText(hue + "°");
                currentColor = Color.HSVToColor(new float[]{hue, currentSat / 100f, 1f});
                stickPreview.setPreview(currentColor, currentPower);
                huePickerManual.setHue(hue);
                huePickerProximity.setHue(hue);
            }

            @Override
            public void onCommit(int hue) {
                sendSingleParam("Hue", hue);
            }
        };
        huePickerManual.setOnHueChanged(hueListener);
        huePickerProximity.setOnHueChanged(hueListener);

        SeekBar.OnSeekBarChangeListener satListener = new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar seekBar, int p, boolean fromUser) {
                currentSat = p;
                txtSaturation.setText(p + "%");
                txtProximitySaturation.setText(p + "%");
            }
            @Override public void onStartTrackingTouch(SeekBar seekBar) {}
            @Override
            public void onStopTrackingTouch(SeekBar seekBar) {
                sendSingleParam("Saturation", seekBar.getProgress());
            }
        };
        seekSaturation.setOnSeekBarChangeListener(satListener);
        seekProximitySaturation.setOnSeekBarChangeListener(satListener);

        switchProximity.setOnCheckedChangeListener((b, checked) -> {
            if (!isUpdatingUi) sendSingleParam("proximity_enabled", checked);
        });

        switchShake.setOnCheckedChangeListener((b, checked) -> {
            if (!isUpdatingUi) sendSingleParam("shake_enabled", checked);
        });

        seekRssi.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar seekBar, int p, boolean fromUser) {
                txtRssi.setText((p - 95) + " dBm");
            }
            @Override public void onStartTrackingTouch(SeekBar seekBar) {}
            @Override
            public void onStopTrackingTouch(SeekBar seekBar) {
                sendSingleParam("proximity_threshold", seekBar.getProgress() - 95);
            }
        });
    }

    private void renderSwatches(LinearLayout container) {
        container.removeAllViews();
        float d = getResources().getDisplayMetrics().density;
        for (int col : QUICK_COLORS) {
            FrameLayout slot = new FrameLayout(this);
            container.addView(slot, new LinearLayout.LayoutParams(0, Math.round(45 * d), 1f));

            View dot = new View(this);
            boolean sel = (col == currentColor);
            GradientDrawable gd = new GradientDrawable();
            gd.setShape(GradientDrawable.OVAL);
            gd.setColor(col);
            gd.setStroke(Math.round((sel ? 3 : 1) * d), sel ? Color.WHITE : 0x33000000);
            dot.setBackground(gd);
            if (sel) dot.setElevation(4 * d);
            slot.addView(dot, new FrameLayout.LayoutParams(Math.round(35 * d), Math.round(35 * d), Gravity.CENTER));

            slot.setOnClickListener(v -> {
                currentColor = col;
                float[] hsv = new float[3];
                Color.colorToHSV(col, hsv);
                currentHue = Math.round(hsv[0]);
                currentSat = Math.round(hsv[1] * 100f);
                isUpdatingUi = true;
                huePickerManual.setHue(currentHue);
                huePickerProximity.setHue(currentHue);
                txtHue.setText(currentHue + "°");
                seekSaturation.setProgress(currentSat);
                seekProximitySaturation.setProgress(currentSat);
                txtSaturation.setText(currentSat + "%");
                txtProximitySaturation.setText(currentSat + "%");
                isUpdatingUi = false;
                String hex = String.format("#%02X%02X%02X", Color.red(col), Color.green(col), Color.blue(col));
                sendUserColor(hex);
                renderSwatches(swatchesManual);
                renderSwatches(swatchesProximity);
                stickPreview.setPreview(currentColor, currentPower);
            });
        }
    }

    private void fetchLatestParams() {
        if (System.currentTimeMillis() - lastUserActionMs < USER_ACTION_LOCK_MS) {
            return;
        }
        final long reqTime = System.currentTimeMillis();
        networkApiManager.getParamsValues(device.getNodeId(), new ApiResponseListener() {
            @Override
            public void onSuccess(Bundle data) {
                runOnUiThread(() -> {
                    if (lastUserActionMs <= reqTime
                            && System.currentTimeMillis() - lastUserActionMs >= USER_ACTION_LOCK_MS) {
                        refreshFromDeviceModel();
                    }
                });
            }
            @Override public void onResponseFailure(Exception e) { runOnUiThread(() -> updateConnectionLabel(false)); }
            @Override public void onNetworkFailure(Exception e) { runOnUiThread(() -> updateConnectionLabel(false)); }
        });
    }

    private void refreshFromDeviceModel() {
        EspNode node = espApp.nodeMap.get(device.getNodeId());
        if (node != null && node.getDevices() != null) {
            for (Device d : node.getDevices()) {
                if (d.getDeviceName() != null && d.getDeviceName().equals(device.getDeviceName())) {
                    device = d;
                    break;
                }
            }
        }
        updateConnectionLabel(true);
        if (device.getParams() == null) return;

        isUpdatingUi = true;
        for (Param p : device.getParams()) {
            String name = p.getName();
            if ("Power".equals(name)) {
                currentPower = p.getSwitchStatus();
                switchPower.setChecked(currentPower);
            } else if ("Brightness".equals(name)) {
                int b = (int) p.getValue();
                seekBrightness.setProgress(b);
                txtBrightness.setText(b + "%");
            } else if ("Hue".equals(name)) {
                currentHue = (int) p.getValue();
                huePickerManual.setHue(currentHue);
                huePickerProximity.setHue(currentHue);
                txtHue.setText(currentHue + "°");
            } else if ("Saturation".equals(name)) {
                currentSat = (int) p.getValue();
                seekSaturation.setProgress(currentSat);
                seekProximitySaturation.setProgress(currentSat);
                txtSaturation.setText(currentSat + "%");
                txtProximitySaturation.setText(currentSat + "%");
            } else if ("control_mode".equals(name) && p.getLabelValue() != null) {
                currentMode = p.getLabelValue();
            } else if ("manual_effect".equals(name) && p.getLabelValue() != null) {
                currentEffect = p.getLabelValue();
            } else if ("proximity_enabled".equals(name)) {
                switchProximity.setChecked(p.getSwitchStatus());
            } else if ("shake_enabled".equals(name)) {
                switchShake.setChecked(p.getSwitchStatus());
            } else if ("proximity_threshold".equals(name)) {
                int dbm = (int) p.getValue();
                seekRssi.setProgress(Math.max(0, Math.min(65, dbm + 95)));
                txtRssi.setText(dbm + " dBm");
            } else if ("active_color".equals(name) && p.getLabelValue() != null) {
                try {
                    currentColor = Color.parseColor(p.getLabelValue());
                } catch (IllegalArgumentException ignored) {}
            } else if ("battery_level".equals(name)) {
                int battPct = (int) p.getValue();
                if (p.getLabelValue() != null && !p.getLabelValue().isEmpty()) {
                    try {
                        battPct = Integer.parseInt(p.getLabelValue().trim());
                    } catch (NumberFormatException ignored) {}
                }
                battPct = Math.max(0, Math.min(100, battPct));
                txtBatteryLevel.setText("🔋 " + battPct + "%");
                if (battPct < 15) {
                    txtBatteryLevel.setTextColor(Color.parseColor("#DC2626"));
                } else if (battPct < 30) {
                    txtBatteryLevel.setTextColor(Color.parseColor("#D97706"));
                } else {
                    txtBatteryLevel.setTextColor(Color.parseColor("#16A34A"));
                }
            }
        }

        effectStatic.setChecked(true);
        stickPreview.setPreview(currentColor, currentPower);
        renderSwatches(swatchesManual);
        renderSwatches(swatchesProximity);
        applyModeUi();
        isUpdatingUi = false;
    }

    private void applyModeUi() {
        styleModeChip(modeEvent, "EVENT".equalsIgnoreCase(currentMode));
        styleModeChip(modeProximity, "PROXIMITY".equalsIgnoreCase(currentMode));
        styleModeChip(modeManual, "MANUAL".equalsIgnoreCase(currentMode));
        styleModeChip(modeMusic, "MUSIC".equalsIgnoreCase(currentMode));

        panelEvent.setVisibility("EVENT".equalsIgnoreCase(currentMode) ? View.VISIBLE : View.GONE);
        panelProximity.setVisibility("PROXIMITY".equalsIgnoreCase(currentMode) ? View.VISIBLE : View.GONE);
        panelManual.setVisibility("MANUAL".equalsIgnoreCase(currentMode) ? View.VISIBLE : View.GONE);
        panelMusic.setVisibility("MUSIC".equalsIgnoreCase(currentMode) ? View.VISIBLE : View.GONE);
    }

    private void styleModeChip(TextView tv, boolean active) {
        int col = getResources().getColor(active ? R.color.primary_dark : R.color.ink);
        tv.setBackgroundResource(active ? R.drawable.bg_soft : R.drawable.bg_chip);
        tv.setTextColor(col);
        TextViewCompat.setCompoundDrawableTintList(tv, ColorStateList.valueOf(col));
    }

    private void updateConnectionLabel(boolean reachable) {
        boolean isLocal = espApp.localDeviceMap.containsKey(device.getNodeId());
        EspNode node = espApp.nodeMap.get(device.getNodeId());
        boolean isOnline = node != null && node.isOnline();
        if (isLocal) {
            txtDeviceStatus.setText("● Online · Local LAN");
            txtDeviceStatus.setTextColor(getResources().getColor(R.color.good));
        } else if (isOnline && reachable) {
            txtDeviceStatus.setText("● Online · RainMaker");
            txtDeviceStatus.setTextColor(getResources().getColor(R.color.good));
        } else {
            txtDeviceStatus.setText("● Offline");
            txtDeviceStatus.setTextColor(getResources().getColor(R.color.muted));
        }
    }

    private void updateLocalParam(String paramName, Object value) {
        if (device == null || device.getParams() == null) return;
        for (Param p : device.getParams()) {
            if (paramName.equals(p.getName())) {
                if (value instanceof Boolean) {
                    p.setSwitchStatus((Boolean) value);
                } else if (value instanceof Number) {
                    p.setValue(((Number) value).floatValue());
                } else {
                    p.setLabelValue(String.valueOf(value));
                }
                break;
            }
        }
    }

    private void sendSingleParam(String paramName, Object value) {
        lastUserActionMs = System.currentTimeMillis();
        updateLocalParam(paramName, value);

        JsonObject params = new JsonObject();
        if (value instanceof Boolean) params.addProperty(paramName, (Boolean) value);
        else if (value instanceof Number) params.addProperty(paramName, (Number) value);
        else params.addProperty(paramName, String.valueOf(value));

        String devName = device.getDeviceName() != null ? device.getDeviceName() : "Lightstick";
        JsonObject body = new JsonObject();
        body.add(devName, params);

        if ("control_mode".equals(paramName)) {
            currentMode = String.valueOf(value);
            applyModeUi();
        } else if ("Power".equals(paramName) && value instanceof Boolean) {
            currentPower = (Boolean) value;
            stickPreview.setPreview(currentColor, currentPower);
        }

        networkApiManager.updateParamValue(device.getNodeId(), body, new ApiResponseListener() {
            @Override public void onSuccess(Bundle data) { /* Keep optimistic UI until next poll */ }
            @Override public void onResponseFailure(Exception e) {
                runOnUiThread(() -> android.widget.Toast.makeText(
                        LightstickControlActivity.this,
                        "Lỗi gửi lệnh: " + (e != null ? e.getMessage() : "unknown"),
                        android.widget.Toast.LENGTH_SHORT).show());
            }
            @Override public void onNetworkFailure(Exception e) {
                runOnUiThread(() -> android.widget.Toast.makeText(
                        LightstickControlActivity.this,
                        "Lỗi mạng: " + (e != null ? e.getMessage() : "network"),
                        android.widget.Toast.LENGTH_SHORT).show());
            }
        });
    }

    private void sendUserColor(String hex) {
        lastUserActionMs = System.currentTimeMillis();
        updateLocalParam("personal_color", hex);
        updateLocalParam("active_color", hex);

        String devName = device.getDeviceName() != null ? device.getDeviceName() : "Lightstick";
        JsonObject params = new JsonObject();
        params.addProperty("personal_color", hex);
        JsonObject body = new JsonObject();
        body.add(devName, params);

        networkApiManager.updateParamValue(device.getNodeId(), body, new ApiResponseListener() {
            @Override public void onSuccess(Bundle data) { /* Keep optimistic UI until next poll */ }
            @Override public void onResponseFailure(Exception e) {
                runOnUiThread(() -> android.widget.Toast.makeText(
                        LightstickControlActivity.this,
                        "Lỗi đổi màu: " + (e != null ? e.getMessage() : "unknown"),
                        android.widget.Toast.LENGTH_SHORT).show());
            }
            @Override public void onNetworkFailure(Exception e) {
                runOnUiThread(() -> android.widget.Toast.makeText(
                        LightstickControlActivity.this,
                        "Lỗi mạng: " + (e != null ? e.getMessage() : "network"),
                        android.widget.Toast.LENGTH_SHORT).show());
            }
        });
    }

    public static boolean isLightstickDevice(Device d) {
        if (d == null) return false;
        if ("Lightstick".equalsIgnoreCase(d.getDeviceName())) return true;
        if (d.getParams() != null) {
            for (Param p : d.getParams()) {
                if ("control_mode".equals(p.getName())) return true;
            }
        }
        return false;
    }
}
