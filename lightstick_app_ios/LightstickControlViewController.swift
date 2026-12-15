import UIKit

final class LightstickControlViewController: UIViewController {
    var device: Device!

    private let pollIntervalSec: TimeInterval = 7.0
    private let userActionLockSec: TimeInterval = 2.5

    private var pollTimer: Timer?
    private var isUpdatingUi = false
    private var lastUserActionTime: Date = .distantPast

    private var currentMode = "MANUAL"
    private var currentHue = 180
    private var currentSat = 100
    private var currentColor = UIColor(red: 0, green: 1, blue: 1, alpha: 1)
    private var currentPower = true

    // Header UI
    private let lblTitle = UILabel()
    private let lblStatus = UILabel()
    private let lblBattery = UILabel()

    // Main Card UI
    private let stickPreview = LightstickPreviewView()
    private let switchPower = UISwitch()
    private let lblBrightnessVal = UILabel()
    private let sliderBrightness = UISlider()

    // Mode Buttons
    private let btnModeEvent = UIButton(type: .system)
    private let btnModeProximity = UIButton(type: .system)
    private let btnModeManual = UIButton(type: .system)
    private let btnModeMusic = UIButton(type: .system)

    // Mode Panels
    private let panelManual = LightstickStyle.makeCard()
    private let panelProximity = LightstickStyle.makeCard()
    private let panelEvent = LightstickStyle.makeCard()
    private let panelMusic = LightstickStyle.makeCard()

    // Manual Panel Controls
    private let swatchesManual = UIStackView()
    private let lblHueVal = UILabel()
    private let huePickerManual = HuePickerView()
    private let lblSatVal = UILabel()
    private let sliderSat = UISlider()
    private let switchShake = UISwitch()

    // Proximity Panel Controls
    private let switchProximity = UISwitch()
    private let lblRssiVal = UILabel()
    private let sliderRssi = UISlider()
    private let swatchesProximity = UIStackView()
    private let huePickerProximity = HuePickerView()
    private let lblProxSatVal = UILabel()
    private let sliderProxSat = UISlider()

    static func isLightstickDevice(_ device: Device) -> Bool {
        guard let params = device.params else { return false }
        return params.contains { p in
            let n = p.name ?? ""
            return n == "control_mode" || n == "personal_color" || n == "active_color"
        }
    }

    override func viewDidLoad() {
        super.viewDidLoad()
        view.backgroundColor = LightstickStyle.bgPage
        setupLayout()
        setupActions()
        lblTitle.text = device?.getDeviceName() ?? "Lightstick"
        refreshFromDeviceModel()
    }

    override func viewWillAppear(_ animated: Bool) {
        super.viewWillAppear(animated)
        navigationController?.setNavigationBarHidden(true, animated: animated)
        tabBarController?.tabBar.isHidden = true
        fetchLatestParams()
        pollTimer = Timer.scheduledTimer(withTimeInterval: pollIntervalSec, repeats: true) { [weak self] _ in
            self?.fetchLatestParams()
        }
    }

    override func viewWillDisappear(_ animated: Bool) {
        super.viewWillDisappear(animated)
        pollTimer?.invalidate()
        pollTimer = nil
    }

    // MARK: - Layout

    private func setupLayout() {
        // Header
        let header = UIView()
        header.backgroundColor = .white
        header.translatesAutoresizingMaskIntoConstraints = false
        view.addSubview(header)

        let btnBack = UIButton(type: .system)
        btnBack.setTitle("‹ Back", for: .normal)
        btnBack.titleLabel?.font = .systemFont(ofSize: 16, weight: .semibold)
        btnBack.tintColor = LightstickStyle.primary
        btnBack.addTarget(self, action: #selector(onBackTapped), for: .touchUpInside)

        let btnMore = UIButton(type: .system)
        btnMore.setTitle("⋮", for: .normal)
        btnMore.titleLabel?.font = .systemFont(ofSize: 22, weight: .bold)
        btnMore.tintColor = LightstickStyle.ink
        btnMore.addTarget(self, action: #selector(onMoreTapped), for: .touchUpInside)

        lblTitle.font = .systemFont(ofSize: 18, weight: .bold)
        lblTitle.textColor = LightstickStyle.ink

        lblStatus.font = .systemFont(ofSize: 12, weight: .medium)
        lblStatus.textColor = LightstickStyle.muted

        lblBattery.font = .systemFont(ofSize: 12, weight: .bold)
        lblBattery.text = "🔋 --%"
        lblBattery.textColor = UIColor(red: 0.09, green: 0.64, blue: 0.29, alpha: 1)

        let titleStack = UIStackView(arrangedSubviews: [lblTitle, lblStatus])
        titleStack.axis = .vertical
        titleStack.spacing = 2

        let headerRow = UIStackView(arrangedSubviews: [btnBack, titleStack, lblBattery, btnMore])
        headerRow.axis = .horizontal
        headerRow.alignment = .center
        headerRow.spacing = 10
        headerRow.translatesAutoresizingMaskIntoConstraints = false
        header.addSubview(headerRow)

        let scroll = UIScrollView()
        scroll.translatesAutoresizingMaskIntoConstraints = false
        view.addSubview(scroll)

        let contentStack = UIStackView()
        contentStack.axis = .vertical
        contentStack.spacing = 14
        contentStack.translatesAutoresizingMaskIntoConstraints = false
        scroll.addSubview(contentStack)

        NSLayoutConstraint.activate([
            header.topAnchor.constraint(equalTo: view.topAnchor),
            header.leadingAnchor.constraint(equalTo: view.leadingAnchor),
            header.trailingAnchor.constraint(equalTo: view.trailingAnchor),

            headerRow.topAnchor.constraint(equalTo: view.safeAreaLayoutGuide.topAnchor, constant: 8),
            headerRow.leadingAnchor.constraint(equalTo: header.leadingAnchor, constant: 16),
            headerRow.trailingAnchor.constraint(equalTo: header.trailingAnchor, constant: -16),
            headerRow.bottomAnchor.constraint(equalTo: header.bottomAnchor, constant: -10),

            scroll.topAnchor.constraint(equalTo: header.bottomAnchor),
            scroll.leadingAnchor.constraint(equalTo: view.leadingAnchor),
            scroll.trailingAnchor.constraint(equalTo: view.trailingAnchor),
            scroll.bottomAnchor.constraint(equalTo: view.bottomAnchor),

            contentStack.topAnchor.constraint(equalTo: scroll.topAnchor, constant: 14),
            contentStack.leadingAnchor.constraint(equalTo: scroll.leadingAnchor, constant: 16),
            contentStack.trailingAnchor.constraint(equalTo: scroll.trailingAnchor, constant: -16),
            contentStack.bottomAnchor.constraint(equalTo: scroll.bottomAnchor, constant: -24),
            contentStack.widthAnchor.constraint(equalTo: scroll.widthAnchor, constant: -32)
        ])

        // 1. Top Power + Brightness + Preview Card
        let mainCard = LightstickStyle.makeCard()
        let mainRow = UIStackView()
        mainRow.axis = .horizontal
        mainRow.spacing = 12
        mainRow.alignment = .center
        mainRow.translatesAutoresizingMaskIntoConstraints = false
        mainCard.addSubview(mainRow)

        stickPreview.translatesAutoresizingMaskIntoConstraints = false
        stickPreview.widthAnchor.constraint(equalToConstant: 88).isActive = true
        stickPreview.heightAnchor.constraint(equalToConstant: 140).isActive = true

        let powerRow = makeSwitchRow(title: "Power", toggle: switchPower)
        let brightHeader = makeValueHeader(title: "Brightness", valueLabel: lblBrightnessVal, defaultText: "25%")
        sliderBrightness.minimumValue = 0
        sliderBrightness.maximumValue = 100
        sliderBrightness.value = 25
        sliderBrightness.tintColor = LightstickStyle.primary

        let rightCol = UIStackView(arrangedSubviews: [powerRow, brightHeader, sliderBrightness])
        rightCol.axis = .vertical
        rightCol.spacing = 10

        mainRow.addArrangedSubview(stickPreview)
        mainRow.addArrangedSubview(rightCol)
        pinToEdges(mainRow, in: mainCard, inset: 16)
        contentStack.addArrangedSubview(mainCard)

        // 2. Mode Selector
        let modeRow = UIStackView(arrangedSubviews: [btnModeEvent, btnModeProximity, btnModeManual, btnModeMusic])
        modeRow.axis = .horizontal
        modeRow.distribution = .fillEqually
        modeRow.spacing = 6
        modeRow.heightAnchor.constraint(equalToConstant: 46).isActive = true
        for (btn, title) in [(btnModeEvent, "Event"), (btnModeProximity, "Proximity"), (btnModeManual, "Manual"), (btnModeMusic, "Music")] {
            btn.setTitle(title, for: .normal)
            btn.titleLabel?.font = .systemFont(ofSize: 13, weight: .semibold)
            btn.layer.cornerRadius = 12
        }
        contentStack.addArrangedSubview(modeRow)

        // 3. Manual Panel
        buildManualPanel()
        contentStack.addArrangedSubview(panelManual)

        // 4. Proximity Panel
        buildProximityPanel()
        contentStack.addArrangedSubview(panelProximity)

        // 5. Event Panel
        buildInfoPanel(panelEvent, title: "Event Mode", body: "Lightstick follows live broadcast commands sent from Organizer (broker.emqx.io).")
        contentStack.addArrangedSubview(panelEvent)

        // 6. Music Panel
        buildInfoPanel(panelMusic, title: "Music Sync Mode", body: "Lightstick reacts dynamically to ambient music & beat via INMP441 I2S microphone.")
        contentStack.addArrangedSubview(panelMusic)
    }

    private func buildManualPanel() {
        let lblColor = makeHeading("Color")
        setupSwatchRow(swatchesManual)

        let hueHeader = makeValueHeader(title: "Hue", valueLabel: lblHueVal, defaultText: "180°")
        huePickerManual.heightAnchor.constraint(equalToConstant: 36).isActive = true

        let satHeader = makeValueHeader(title: "Saturation", valueLabel: lblSatVal, defaultText: "100%")
        sliderSat.minimumValue = 0
        sliderSat.maximumValue = 100
        sliderSat.value = 100
        sliderSat.tintColor = LightstickStyle.primary

        let shakeRow = makeSwitchRow(title: "Shake to change color", toggle: switchShake)

        let stack = UIStackView(arrangedSubviews: [
            lblColor, swatchesManual,
            hueHeader, huePickerManual,
            satHeader, sliderSat,
            shakeRow
        ])
        stack.axis = .vertical
        stack.spacing = 10
        stack.translatesAutoresizingMaskIntoConstraints = false
        panelManual.addSubview(stack)
        pinToEdges(stack, in: panelManual, inset: 16)
    }

    private func buildProximityPanel() {
        let enRow = makeSwitchRow(title: "Enable BLE pairing", toggle: switchProximity)
        let hint = UILabel()
        hint.text = "Gậy bật Proximity trước làm Leader và chia sẻ màu cho Follower ở gần."
        hint.font = .systemFont(ofSize: 12)
        hint.textColor = LightstickStyle.muted
        hint.numberOfLines = 0

        let rssiHeader = makeValueHeader(title: "RSSI threshold", valueLabel: lblRssiVal, defaultText: "-75 dBm")
        sliderRssi.minimumValue = -95
        sliderRssi.maximumValue = -30
        sliderRssi.value = -75
        sliderRssi.tintColor = LightstickStyle.primary

        let lblLeader = makeHeading("Leader Color")
        setupSwatchRow(swatchesProximity)
        huePickerProximity.heightAnchor.constraint(equalToConstant: 36).isActive = true

        let satHeader = makeValueHeader(title: "Saturation", valueLabel: lblProxSatVal, defaultText: "100%")
        sliderProxSat.minimumValue = 0
        sliderProxSat.maximumValue = 100
        sliderProxSat.value = 100
        sliderProxSat.tintColor = LightstickStyle.primary

        let stack = UIStackView(arrangedSubviews: [
            enRow, hint,
            rssiHeader, sliderRssi,
            lblLeader, swatchesProximity,
            huePickerProximity,
            satHeader, sliderProxSat
        ])
        stack.axis = .vertical
        stack.spacing = 10
        stack.translatesAutoresizingMaskIntoConstraints = false
        panelProximity.addSubview(stack)
        pinToEdges(stack, in: panelProximity, inset: 16)
    }

    private func buildInfoPanel(_ card: UIView, title: String, body: String) {
        let t = makeHeading(title)
        let b = UILabel()
        b.text = body
        b.font = .systemFont(ofSize: 14)
        b.textColor = LightstickStyle.muted
        b.numberOfLines = 0
        let stack = UIStackView(arrangedSubviews: [t, b])
        stack.axis = .vertical
        stack.spacing = 8
        stack.translatesAutoresizingMaskIntoConstraints = false
        card.addSubview(stack)
        pinToEdges(stack, in: card, inset: 16)
    }

    // MARK: - Actions

    private func setupActions() {
        switchPower.addTarget(self, action: #selector(onPowerChanged), for: .valueChanged)
        sliderBrightness.addTarget(self, action: #selector(onBrightnessSlide), for: .valueChanged)
        sliderBrightness.addTarget(self, action: #selector(onBrightnessCommit), for: [.touchUpInside, .touchUpOutside])

        btnModeEvent.addTarget(self, action: #selector(onModeEvent), for: .touchUpInside)
        btnModeProximity.addTarget(self, action: #selector(onModeProximity), for: .touchUpInside)
        btnModeManual.addTarget(self, action: #selector(onModeManual), for: .touchUpInside)
        btnModeMusic.addTarget(self, action: #selector(onModeMusic), for: .touchUpInside)

        let hueChange: (Int) -> Void = { [weak self] h in
            guard let self = self else { return }
            self.currentHue = h
            self.lblHueVal.text = "\(h)°"
            self.currentColor = UIColor(hue: CGFloat(h) / 360.0, saturation: CGFloat(self.currentSat) / 100.0, brightness: 1, alpha: 1)
            self.stickPreview.setPreview(color: self.currentColor, power: self.currentPower)
            self.huePickerManual.setHue(h)
            self.huePickerProximity.setHue(h)
        }
        let hueCommit: (Int) -> Void = { [weak self] h in
            self?.sendSingleParam("Hue", h)
        }
        huePickerManual.onChange = hueChange
        huePickerManual.onCommit = hueCommit
        huePickerProximity.onChange = hueChange
        huePickerProximity.onCommit = hueCommit

        sliderSat.addTarget(self, action: #selector(onSatSlide(_:)), for: .valueChanged)
        sliderSat.addTarget(self, action: #selector(onSatCommit(_:)), for: [.touchUpInside, .touchUpOutside])
        sliderProxSat.addTarget(self, action: #selector(onSatSlide(_:)), for: .valueChanged)
        sliderProxSat.addTarget(self, action: #selector(onSatCommit(_:)), for: [.touchUpInside, .touchUpOutside])

        switchShake.addTarget(self, action: #selector(onShakeChanged), for: .valueChanged)
        switchProximity.addTarget(self, action: #selector(onProxChanged), for: .valueChanged)

        sliderRssi.addTarget(self, action: #selector(onRssiSlide), for: .valueChanged)
        sliderRssi.addTarget(self, action: #selector(onRssiCommit), for: [.touchUpInside, .touchUpOutside])
    }

    @objc private func onBackTapped() {
        navigationController?.popViewController(animated: true)
    }

    @objc private func onMoreTapped() {
        let sheet = UIAlertController(title: nil, message: nil, preferredStyle: .actionSheet)
        sheet.addAction(UIAlertAction(title: "Device Info (OTA / Share)", style: .default) { [weak self] _ in
            guard let self = self, let node = self.device.node else { return }
            let sb = UIStoryboard(name: "DeviceDetail", bundle: nil)
            if let vc = sb.instantiateViewController(withIdentifier: "nodeDetailsVC") as? NodeDetailsViewController {
                vc.currentNode = node
                self.navigationController?.pushViewController(vc, animated: true)
            }
        })
        sheet.addAction(UIAlertAction(title: "Raw Parameters", style: .default) { [weak self] _ in
            guard let self = self else { return }
            let sb = UIStoryboard(name: "DeviceDetail", bundle: nil)
            if let vc = sb.instantiateViewController(withIdentifier: Constants.deviceTraitListVCIdentifier) as? DeviceTraitListViewController {
                vc.device = self.device
                self.navigationController?.pushViewController(vc, animated: true)
            }
        })
        sheet.addAction(UIAlertAction(title: "Cancel", style: .cancel))
        present(sheet, animated: true)
    }

    @objc private func onPowerChanged() {
        currentPower = switchPower.isOn
        stickPreview.setPreview(color: currentColor, power: currentPower)
        if !isUpdatingUi { sendSingleParam("Power", currentPower) }
    }

    @objc private func onBrightnessSlide() {
        lblBrightnessVal.text = "\(Int(round(sliderBrightness.value)))%"
    }

    @objc private func onBrightnessCommit() {
        sendSingleParam("Brightness", Int(round(sliderBrightness.value)))
    }

    @objc private func onModeEvent() { sendMode("EVENT") }
    @objc private func onModeProximity() { sendMode("PROXIMITY") }
    @objc private func onModeManual() { sendMode("MANUAL") }
    @objc private func onModeMusic() { sendMode("MUSIC") }

    private func sendMode(_ mode: String) {
        currentMode = mode
        applyModeUi()
        sendSingleParam("control_mode", mode)
    }

    @objc private func onSatSlide(_ sender: UISlider) {
        currentSat = Int(round(sender.value))
        lblSatVal.text = "\(currentSat)%"
        lblProxSatVal.text = "\(currentSat)%"
        sliderSat.value = Float(currentSat)
        sliderProxSat.value = Float(currentSat)
    }

    @objc private func onSatCommit(_ sender: UISlider) {
        sendSingleParam("Saturation", Int(round(sender.value)))
    }

    @objc private func onShakeChanged() {
        if !isUpdatingUi { sendSingleParam("shake_enabled", switchShake.isOn) }
    }

    @objc private func onProxChanged() {
        if !isUpdatingUi { sendSingleParam("proximity_enabled", switchProximity.isOn) }
    }

    @objc private func onRssiSlide() {
        lblRssiVal.text = "\(Int(round(sliderRssi.value))) dBm"
    }

    @objc private func onRssiCommit() {
        sendSingleParam("proximity_threshold", Int(round(sliderRssi.value)))
    }

    // MARK: - RainMaker Sync

    private func sendSingleParam(_ key: String, _ value: Any) {
        lastUserActionTime = Date()
        let devName = device.name ?? "Lightstick"
        DeviceControlHelper.updateParam(
            nodeID: device.node?.node_id,
            parameter: [devName: [key: value]],
            delegate: nil
        )
    }

    private func fetchLatestParams() {
        if Date().timeIntervalSince(lastUserActionTime) < userActionLockSec { return }
        let reqTime = Date()
        NetworkManager.shared.getDeviceParam(device: device) { [weak self] _ in
            DispatchQueue.main.async {
                guard let self = self else { return }
                if self.lastUserActionTime <= reqTime &&
                    Date().timeIntervalSince(self.lastUserActionTime) >= self.userActionLockSec {
                    self.refreshFromDeviceModel()
                }
            }
        }
    }

    private func refreshFromDeviceModel() {
        let local = device.node?.localNetwork ?? false
        let online = device.node?.isConnected ?? false
        if local {
            lblStatus.text = "● Local WLAN"
            lblStatus.textColor = UIColor(red: 0.09, green: 0.64, blue: 0.29, alpha: 1)
        } else if online {
            lblStatus.text = "● Online"
            lblStatus.textColor = UIColor(red: 0.09, green: 0.64, blue: 0.29, alpha: 1)
        } else {
            lblStatus.text = "● Offline"
            lblStatus.textColor = UIColor(red: 0.86, green: 0.15, blue: 0.15, alpha: 1)
        }

        guard let params = device.params else { return }
        isUpdatingUi = true
        for p in params {
            let name = p.name ?? ""
            switch name {
            case "Power":
                if let b = p.value as? Bool {
                    currentPower = b
                    switchPower.isOn = b
                }
            case "Brightness":
                if let v = asInt(p.value) {
                    sliderBrightness.value = Float(v)
                    lblBrightnessVal.text = "\(v)%"
                }
            case "Hue":
                if let h = asInt(p.value) {
                    currentHue = h
                    huePickerManual.setHue(h)
                    huePickerProximity.setHue(h)
                    lblHueVal.text = "\(h)°"
                }
            case "Saturation":
                if let s = asInt(p.value) {
                    currentSat = s
                    sliderSat.value = Float(s)
                    sliderProxSat.value = Float(s)
                    lblSatVal.text = "\(s)%"
                    lblProxSatVal.text = "\(s)%"
                }
            case "control_mode":
                if let m = p.value as? String { currentMode = m }
            case "proximity_enabled":
                if let b = p.value as? Bool { switchProximity.isOn = b }
            case "shake_enabled":
                if let b = p.value as? Bool { switchShake.isOn = b }
            case "proximity_threshold":
                if let dbm = asInt(p.value) {
                    sliderRssi.value = Float(dbm)
                    lblRssiVal.text = "\(dbm) dBm"
                }
            case "active_color":
                if let hex = p.value as? String, let col = LightstickStyle.color(fromHex: hex) {
                    currentColor = col
                }
            case "battery_level":
                if let pct = asInt(p.value) {
                    let clamped = max(0, min(100, pct))
                    lblBattery.text = "🔋 \(clamped)%"
                    if clamped < 15 {
                        lblBattery.textColor = UIColor(red: 0.86, green: 0.15, blue: 0.15, alpha: 1)
                    } else if clamped < 30 {
                        lblBattery.textColor = UIColor(red: 0.85, green: 0.47, blue: 0.02, alpha: 1)
                    } else {
                        lblBattery.textColor = UIColor(red: 0.09, green: 0.64, blue: 0.29, alpha: 1)
                    }
                }
            default:
                break
            }
        }
        stickPreview.setPreview(color: currentColor, power: currentPower)
        applyModeUi()
        isUpdatingUi = false
    }

    private func applyModeUi() {
        let m = currentMode.uppercased()
        styleModeBtn(btnModeEvent, active: m == "EVENT")
        styleModeBtn(btnModeProximity, active: m == "PROXIMITY")
        styleModeBtn(btnModeManual, active: m == "MANUAL")
        styleModeBtn(btnModeMusic, active: m == "MUSIC")

        panelManual.isHidden = (m != "MANUAL")
        panelProximity.isHidden = (m != "PROXIMITY")
        panelEvent.isHidden = (m != "EVENT")
        panelMusic.isHidden = (m != "MUSIC")
    }

    private func styleModeBtn(_ btn: UIButton, active: Bool) {
        btn.backgroundColor = active ? LightstickStyle.primarySoft : .white
        btn.setTitleColor(active ? LightstickStyle.primary : LightstickStyle.ink, for: .normal)
    }

    // MARK: - Helpers

    private func setupSwatchRow(_ row: UIStackView) {
        row.axis = .horizontal
        row.distribution = .equalSpacing
        row.heightAnchor.constraint(equalToConstant: 44).isActive = true
        for (idx, col) in LightstickStyle.quickColors.enumerated() {
            let btn = UIButton(type: .custom)
            btn.backgroundColor = col
            btn.tag = idx
            btn.layer.cornerRadius = 19
            btn.layer.borderWidth = 2
            btn.layer.borderColor = UIColor(white: 0.88, alpha: 1).cgColor
            btn.widthAnchor.constraint(equalToConstant: 38).isActive = true
            btn.heightAnchor.constraint(equalToConstant: 38).isActive = true
            btn.addTarget(self, action: #selector(onSwatchTapped(_:)), for: .touchUpInside)
            row.addArrangedSubview(btn)
        }
    }

    @objc private func onSwatchTapped(_ sender: UIButton) {
        let col = LightstickStyle.quickColors[sender.tag]
        var h: CGFloat = 0, s: CGFloat = 0, b: CGFloat = 0, a: CGFloat = 0
        col.getHue(&h, saturation: &s, brightness: &b, alpha: &a)
        currentHue = Int(round(h * 360.0)) % 360
        currentSat = 100
        currentColor = col

        isUpdatingUi = true
        huePickerManual.setHue(currentHue)
        huePickerProximity.setHue(currentHue)
        lblHueVal.text = "\(currentHue)°"
        sliderSat.value = 100
        sliderProxSat.value = 100
        lblSatVal.text = "100%"
        lblProxSatVal.text = "100%"
        isUpdatingUi = false

        stickPreview.setPreview(color: currentColor, power: currentPower)
        let hex = LightstickStyle.hexString(from: col)
        lastUserActionTime = Date()
        let devName = device.name ?? "Lightstick"
        DeviceControlHelper.updateParam(
            nodeID: device.node?.node_id,
            parameter: [devName: ["personal_color": hex, "Hue": currentHue, "Saturation": 100]],
            delegate: nil
        )
    }

    private func asInt(_ val: Any?) -> Int? {
        if let i = val as? Int { return i }
        if let d = val as? Double { return Int(round(d)) }
        if let s = val as? String { return Int(s.trimmingCharacters(in: .whitespaces)) }
        return nil
    }

    private func makeHeading(_ text: String) -> UILabel {
        let l = UILabel()
        l.text = text
        l.font = .systemFont(ofSize: 15, weight: .bold)
        l.textColor = LightstickStyle.ink
        return l
    }

    private func makeValueHeader(title: String, valueLabel: UILabel, defaultText: String) -> UIStackView {
        let l = makeHeading(title)
        valueLabel.text = defaultText
        valueLabel.font = .systemFont(ofSize: 14, weight: .semibold)
        valueLabel.textColor = LightstickStyle.muted
        let row = UIStackView(arrangedSubviews: [l, valueLabel])
        row.axis = .horizontal
        return row
    }

    private func makeSwitchRow(title: String, toggle: UISwitch) -> UIStackView {
        toggle.onTintColor = LightstickStyle.primary
        let row = UIStackView(arrangedSubviews: [makeHeading(title), toggle])
        row.axis = .horizontal
        row.alignment = .center
        return row
    }

    private func pinToEdges(_ subview: UIView, in container: UIView, inset: CGFloat) {
        NSLayoutConstraint.activate([
            subview.topAnchor.constraint(equalTo: container.topAnchor, constant: inset),
            subview.leadingAnchor.constraint(equalTo: container.leadingAnchor, constant: inset),
            subview.trailingAnchor.constraint(equalTo: container.trailingAnchor, constant: -inset),
            subview.bottomAnchor.constraint(equalTo: container.bottomAnchor, constant: -inset)
        ])
    }
}
