// Copyright 2020 Espressif Systems (Shanghai) PTE LTD
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

package com.espressif.ui.fragments;

import android.content.DialogInterface;
import android.content.Intent;
import android.graphics.Color;
import android.os.Bundle;
import android.text.InputType;
import android.util.Log;
import android.view.Gravity;
import android.view.LayoutInflater;
import android.view.MenuItem;
import android.view.View;
import android.view.ViewGroup;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import androidx.annotation.NonNull;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.widget.PopupMenu;
import androidx.fragment.app.Fragment;
import androidx.viewpager2.widget.ViewPager2;

import com.espressif.AppConstants;
import com.espressif.EspApplication;
import com.espressif.rainmaker.BuildConfig;
import com.espressif.rainmaker.R;
import com.espressif.ui.activities.AddDeviceActivity;
import com.espressif.ui.activities.EspDeviceActivity;
import com.espressif.ui.activities.EspMainActivity;
import com.espressif.ui.activities.GroupDetailActivity;
import com.espressif.ui.activities.GroupsActivity;
import com.espressif.ui.activities.LightstickControlActivity;
import com.espressif.ui.activities.OrganizerEventActivity;
import com.espressif.ui.adapters.GroupsPageAdapter;
import com.espressif.ui.models.Device;
import com.espressif.ui.models.EspNode;
import com.espressif.ui.models.Group;
import com.espressif.ui.models.Param;
import com.espressif.ui.widgets.LightstickPreviewView;
import com.google.android.material.tabs.TabLayout;
import com.google.android.material.tabs.TabLayoutMediator;

import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.Map;

public class DevicesFragment extends Fragment {

    private static final String TAG = DevicesFragment.class.getSimpleName();

    private ImageView ivMore;
    private TabLayout tabLayout;
    private ViewPager2 groupPager;
    private LinearLayout layoutHomeDevices;
    private TextView tvMyDevicesTitle;

    private EspApplication espApp;
    private GroupsPageAdapter adapter;
    private ArrayList<Group> groups;

    public DevicesFragment() {
        // Required empty public constructor
    }

    public static DevicesFragment newInstance() {
        return new DevicesFragment();
    }

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
    }

    @Override
    public View onCreateView(LayoutInflater inflater, ViewGroup container, Bundle savedInstanceState) {

        View root = inflater.inflate(R.layout.fragment_devices, container, false);
        groups = new ArrayList<>();
        espApp = (EspApplication) getActivity().getApplicationContext();
        init(root);
        updateDeviceUi();
        ((EspMainActivity) getActivity()).setUpdateListener(updateListener);
        return root;
    }

    @Override
    public void onDestroy() {
        ((EspMainActivity) getActivity()).removeUpdateListener(updateListener);
        super.onDestroy();
    }

    EspMainActivity.UiUpdateListener updateListener = new EspMainActivity.UiUpdateListener() {

        @Override
        public void updateUi() {
            updateDeviceUi();
        }
    };

    View.OnClickListener moreBtnClickListener = new View.OnClickListener() {

        @Override
        public void onClick(View view) {

            showPopupMenu(view);
        }
    };

    private void init(View view) {

        tabLayout = view.findViewById(R.id.tab_layout);
        groupPager = view.findViewById(R.id.pager);
        ivMore = view.findViewById(R.id.iv_more);
        layoutHomeDevices = view.findViewById(R.id.layout_home_devices);
        tvMyDevicesTitle = view.findViewById(R.id.tv_my_devices_title);

        if (!BuildConfig.isNodeGroupingSupported) {
            ivMore.setVisibility(View.GONE);
        }

        adapter = new GroupsPageAdapter(getActivity(), groups);
        groupPager.setAdapter(adapter);

        TabLayoutMediator tabLayoutMediator = new TabLayoutMediator(tabLayout, groupPager, new TabLayoutMediator.TabConfigurationStrategy() {

            @Override
            public void onConfigureTab(@NonNull TabLayout.Tab tab, int position) {
                tab.setText("" + groups.get(position).getGroupName());
            }
        });
        tabLayoutMediator.attach();
        ivMore.setOnClickListener(moreBtnClickListener);

        View btnAdd = view.findViewById(R.id.btn_add_device_home);
        if (btnAdd != null) {
            btnAdd.setOnClickListener(v -> startActivity(new Intent(getActivity(), AddDeviceActivity.class)));
        }

        View btnOrg = view.findViewById(R.id.btn_open_organizer);
        if (btnOrg != null) {
            btnOrg.setOnClickListener(v -> showOrganizerAuthDialog());
        }
    }

    private void renderHomeDevicesList() {
        if (layoutHomeDevices == null || getActivity() == null) return;
        layoutHomeDevices.removeAllViews();

        ArrayList<Device> allDevices = new ArrayList<>();
        for (Map.Entry<String, EspNode> entry : espApp.nodeMap.entrySet()) {
            EspNode node = entry.getValue();
            if (node != null && node.getDevices() != null) {
                allDevices.addAll(node.getDevices());
            }
        }

        if (tvMyDevicesTitle != null) {
            tvMyDevicesTitle.setText("My Devices (" + allDevices.size() + ")");
        }

        float d = getResources().getDisplayMetrics().density;
        if (allDevices.isEmpty()) {
            TextView empty = new TextView(getActivity());
            empty.setText("Chưa có thiết bị nào. Bấm dấu + để thêm Lightstick hoặc bấm Organizer bên dưới.");
            empty.setTextColor(getResources().getColor(R.color.muted));
            empty.setPadding(Math.round(8 * d), Math.round(16 * d), Math.round(8 * d), Math.round(16 * d));
            layoutHomeDevices.addView(empty);
            return;
        }

        for (final Device dev : allDevices) {
            LinearLayout card = new LinearLayout(getActivity());
            card.setOrientation(LinearLayout.HORIZONTAL);
            card.setGravity(Gravity.CENTER_VERTICAL);
            card.setBackgroundResource(R.drawable.bg_card);
            card.setElevation(2 * d);
            int pad = Math.round(14 * d);
            card.setPadding(pad, pad, pad, pad);
            LinearLayout.LayoutParams cardLp = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
            cardLp.bottomMargin = Math.round(12 * d);
            card.setLayoutParams(cardLp);

            /* Left Lightstick thumbnail */
            LightstickPreviewView preview = new LightstickPreviewView(getActivity());
            int activeCol = 0xFF27B9D5;
            boolean powerOn = true;
            if (dev.getParams() != null) {
                for (Param p : dev.getParams()) {
                    if ("active_color".equals(p.getName()) && p.getLabelValue() != null) {
                        try { activeCol = Color.parseColor(p.getLabelValue()); } catch (Exception ignored) {}
                    } else if ("Power".equals(p.getName())) {
                        powerOn = p.getSwitchStatus();
                    }
                }
            }
            preview.setPreview(activeCol, powerOn);
            LinearLayout.LayoutParams prevLp = new LinearLayout.LayoutParams(Math.round(42 * d), Math.round(58 * d));
            card.addView(preview, prevLp);

            /* Middle Title + Status */
            LinearLayout info = new LinearLayout(getActivity());
            info.setOrientation(LinearLayout.VERTICAL);
            LinearLayout.LayoutParams infoLp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
            infoLp.setMarginStart(Math.round(12 * d));
            card.addView(info, infoLp);

            TextView tvName = new TextView(getActivity());
            tvName.setText(dev.getUserVisibleName() != null ? dev.getUserVisibleName() : dev.getDeviceName());
            tvName.setTextColor(getResources().getColor(R.color.ink));
            tvName.setTextSize(16);
            tvName.setTypeface(null, android.graphics.Typeface.BOLD);
            info.addView(tvName);

            TextView tvStatus = new TextView(getActivity());
            EspNode node = espApp.nodeMap.get(dev.getNodeId());
            boolean isLocal = espApp.localDeviceMap.containsKey(dev.getNodeId());
            boolean isOnline = node != null && node.isOnline();
            if (isLocal) {
                tvStatus.setText("● Online · Local LAN");
                tvStatus.setTextColor(getResources().getColor(R.color.good));
            } else if (isOnline) {
                tvStatus.setText("● Online · RainMaker");
                tvStatus.setTextColor(getResources().getColor(R.color.good));
            } else {
                tvStatus.setText("● Offline");
                tvStatus.setTextColor(getResources().getColor(R.color.muted));
            }
            tvStatus.setTextSize(12);
            info.addView(tvStatus);

            /* Right Chevron */
            ImageView chev = new ImageView(getActivity());
            chev.setImageResource(R.drawable.ic_chevron);
            card.addView(chev, new LinearLayout.LayoutParams(Math.round(20 * d), Math.round(20 * d)));

            card.setOnClickListener(v -> {
                Class<?> target = LightstickControlActivity.isLightstickDevice(dev)
                        ? LightstickControlActivity.class : EspDeviceActivity.class;
                Intent intent = new Intent(getActivity(), target);
                intent.putExtra(AppConstants.KEY_ESP_DEVICE, dev);
                startActivity(intent);
            });

            layoutHomeDevices.addView(card);
        }
    }

    private void showOrganizerAuthDialog() {
        View dialogView = LayoutInflater.from(getActivity()).inflate(R.layout.dialog_organizer_auth, null);
        final EditText input = dialogView.findViewById(R.id.et_organizer_id);
        TextView btnCancel = dialogView.findViewById(R.id.btn_org_cancel);
        TextView btnConfirm = dialogView.findViewById(R.id.btn_org_confirm);

        AlertDialog dialog = new AlertDialog.Builder(getActivity())
                .setView(dialogView)
                .create();
        if (dialog.getWindow() != null) {
            dialog.getWindow().setBackgroundDrawable(
                    new android.graphics.drawable.ColorDrawable(android.graphics.Color.TRANSPARENT));
        }

        btnCancel.setOnClickListener(v -> dialog.dismiss());
        btnConfirm.setOnClickListener(v -> {
            String entered = input.getText().toString().trim();
            if ("ORG2026".equalsIgnoreCase(entered) || "2026".equalsIgnoreCase(entered)) {
                dialog.dismiss();
                startActivity(new Intent(getActivity(), OrganizerEventActivity.class));
            } else {
                Toast.makeText(getActivity(), "Sai Organizer ID!", Toast.LENGTH_SHORT).show();
            }
        });
        dialog.show();
    }

    private void updateDeviceUi() {

        switch (espApp.getAppState()) {

            case NO_INTERNET:
            case GET_DATA_SUCCESS:
            case GET_DATA_FAILED:
                updateUi(false);
                break;

            case GETTING_DATA:
            case REFRESH_DATA:
                updateUi(true);
                break;
        }
    }

    private void updateUi(boolean isRefreshing) {
        renderHomeDevicesList();
        groups.clear();

        for (Map.Entry<String, Group> entry : espApp.groupMap.entrySet()) {

            String key = entry.getKey();
            Group group = entry.getValue();

            if (group != null) {
                groups.add(group);
            }
        }

        // Sort groups list to display alphabetically.
        Collections.sort(groups, new Comparator<Group>() {

            @Override
            public int compare(Group g1, Group g2) {
                return g1.getGroupName().compareToIgnoreCase(g2.getGroupName());
            }
        });

        groups.add(0, new Group(getString(R.string.group_all_devices)));
        Log.d(TAG, "Number of groups : " + groups.size());
        adapter.notifyDataSetChanged();
        adapter.setRefreshing(isRefreshing);
    }

    private void showPopupMenu(View anchor) {
        PopupMenu popupMenu = new PopupMenu(getActivity(), anchor);
        popupMenu.getMenuInflater().inflate(R.menu.menu_group, popupMenu.getMenu());
        popupMenu.setOnMenuItemClickListener(new PopupMenu.OnMenuItemClickListener() {

            @Override
            public boolean onMenuItemClick(MenuItem item) {

                switch (item.getItemId()) {

                    case R.id.action_create_group:
                        Intent intent = new Intent(getActivity(), GroupDetailActivity.class);
                        intent.putExtra(AppConstants.KEY_OPERATION, AppConstants.KEY_OPERATION_ADD);
                        startActivity(intent);
                        return true;

                    case R.id.action_manage_group:
                        Intent intent1 = new Intent(getActivity(), GroupsActivity.class);
                        startActivity(intent1);
                        return true;

                    default:
                        return false;
                }
            }
        });
        popupMenu.show();
    }
}
