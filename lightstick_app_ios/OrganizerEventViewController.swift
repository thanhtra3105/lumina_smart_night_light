import UIKit

final class OrganizerEventViewController: UIViewController {
    private var selectedScene = 0 // 0=Solid, 1=Breathe, 2=Rainbow, 3=Pulse
    private var isSequenceMode = true
    private var selectedColor = UIColor(red: 0, green: 0.48, blue: 1, alpha: 1)
    private var durationSec = 5
    private var eventRev = 1
    private var sequenceColors: [UIColor] = [
        UIColor(red: 0, green: 0.48, blue: 1, alpha: 1),
        UIColor(red: 0, green: 1, blue: 1, alpha: 1),
        UIColor(red: 0.67, green: 0, blue: 1, alpha: 1)
    ]

    private var sceneButtons: [UIButton] = []
    private let btnSingle = UIButton(type: .system)
    private let btnSequence = UIButton(type: .system)
    private let seqContainer = UIStackView()
    private let lblColorCount = UILabel()
    private let lblHue = UILabel()
    private let huePicker = HuePickerView()
    private let btnAddColor = UIButton(type: .system)
    private let lblDuration = UILabel()
    private let sliderDuration = UISlider()
    private let previewBar = UIStackView()
    private let btnBroadcast = UIButton(type: .system)
    private let lblStatus = UILabel()

    override func viewDidLoad() {
        super.viewDidLoad()
        view.backgroundColor = LightstickStyle.bgPage
        setupLayout()
        renderAll()
    }

    override func viewWillAppear(_ animated: Bool) {
        super.viewWillAppear(animated)
        navigationController?.setNavigationBarHidden(true, animated: animated)
        tabBarController?.tabBar.isHidden = true
    }

    private func setupLayout() {
        let header = UIView()
        header.backgroundColor = .white
        header.translatesAutoresizingMaskIntoConstraints = false
        view.addSubview(header)

        let btnBack = UIButton(type: .system)
        btnBack.setTitle("‹ Back", for: .normal)
        btnBack.titleLabel?.font = .systemFont(ofSize: 16, weight: .semibold)
        btnBack.tintColor = LightstickStyle.primary
        btnBack.addTarget(self, action: #selector(onBack), for: .touchUpInside)

        let title = UILabel()
        title.text = "Organizer Event Broadcast"
        title.font = .systemFont(ofSize: 17, weight: .bold)
        title.textColor = LightstickStyle.ink

        let headerRow = UIStackView(arrangedSubviews: [btnBack, title])
        headerRow.axis = .horizontal
        headerRow.spacing = 12
        headerRow.translatesAutoresizingMaskIntoConstraints = false
        header.addSubview(headerRow)

        let scroll = UIScrollView()
        scroll.translatesAutoresizingMaskIntoConstraints = false
        view.addSubview(scroll)

        let stack = UIStackView()
        stack.axis = .vertical
        stack.spacing = 14
        stack.translatesAutoresizingMaskIntoConstraints = false
        scroll.addSubview(stack)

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

            stack.topAnchor.constraint(equalTo: scroll.topAnchor, constant: 14),
            stack.leadingAnchor.constraint(equalTo: scroll.leadingAnchor, constant: 16),
            stack.trailingAnchor.constraint(equalTo: scroll.trailingAnchor, constant: -16),
            stack.bottomAnchor.constraint(equalTo: scroll.bottomAnchor, constant: -24),
            stack.widthAnchor.constraint(equalTo: scroll.widthAnchor, constant: -32)
        ])

        // 1. Scene Card
        let sceneCard = LightstickStyle.makeCard()
        let sceneRow = UIStackView()
        sceneRow.axis = .horizontal
        sceneRow.distribution = .fillEqually
        sceneRow.spacing = 6
        sceneRow.heightAnchor.constraint(equalToConstant: 42).isActive = true
        for (idx, name) in ["Solid", "Breathe", "Rainbow", "Pulse"].enumerated() {
            let b = UIButton(type: .system)
            b.tag = idx
            b.setTitle(name, for: .normal)
            b.titleLabel?.font = .systemFont(ofSize: 13, weight: .semibold)
            b.layer.cornerRadius = 10
            b.addTarget(self, action: #selector(onSceneTap(_:)), for: .touchUpInside)
            sceneButtons.append(b)
            sceneRow.addArrangedSubview(b)
        }
        addCardContent(sceneCard, title: "Effect Scene", body: [sceneRow])
        stack.addArrangedSubview(sceneCard)

        // 2. Mode & Color Card
        let colorCard = LightstickStyle.makeCard()
        let tabRow = UIStackView(arrangedSubviews: [btnSingle, btnSequence])
        tabRow.axis = .horizontal
        tabRow.distribution = .fillEqually
        tabRow.spacing = 8
        tabRow.heightAnchor.constraint(equalToConstant: 38).isActive = true
        btnSingle.setTitle("Single Color", for: .normal)
        btnSequence.setTitle("Color Sequence", for: .normal)
        btnSingle.layer.cornerRadius = 10
        btnSequence.layer.cornerRadius = 10
        btnSingle.addTarget(self, action: #selector(onSingleTab), for: .touchUpInside)
        btnSequence.addTarget(self, action: #selector(onSeqTab), for: .touchUpInside)

        lblColorCount.font = .systemFont(ofSize: 13, weight: .medium)
        lblColorCount.textColor = LightstickStyle.muted

        seqContainer.axis = .horizontal
        seqContainer.spacing = 8
        seqContainer.heightAnchor.constraint(equalToConstant: 40).isActive = true

        let swatches = UIStackView()
        swatches.axis = .horizontal
        swatches.distribution = .equalSpacing
        swatches.heightAnchor.constraint(equalToConstant: 42).isActive = true
        for (idx, col) in LightstickStyle.quickColors.enumerated() {
            let b = UIButton(type: .custom)
            b.tag = idx
            b.backgroundColor = col
            b.layer.cornerRadius = 18
            b.widthAnchor.constraint(equalToConstant: 36).isActive = true
            b.heightAnchor.constraint(equalToConstant: 36).isActive = true
            b.addTarget(self, action: #selector(onQuickSwatch(_:)), for: .touchUpInside)
            swatches.addArrangedSubview(b)
        }

        lblHue.text = "210°"
        lblHue.font = .systemFont(ofSize: 13, weight: .semibold)
        lblHue.textColor = LightstickStyle.muted
        huePicker.heightAnchor.constraint(equalToConstant: 36).isActive = true
        huePicker.onChange = { [weak self] h in
            guard let self = self else { return }
            self.lblHue.text = "\(h)°"
            self.selectedColor = UIColor(hue: CGFloat(h) / 360.0, saturation: 1, brightness: 1, alpha: 1)
            self.renderPreviewBar()
        }

        btnAddColor.setTitle("+ Add Color to Sequence", for: .normal)
        btnAddColor.backgroundColor = LightstickStyle.primarySoft
        btnAddColor.setTitleColor(LightstickStyle.primary, for: .normal)
        btnAddColor.titleLabel?.font = .systemFont(ofSize: 14, weight: .semibold)
        btnAddColor.layer.cornerRadius = 10
        btnAddColor.heightAnchor.constraint(equalToConstant: 40).isActive = true
        btnAddColor.addTarget(self, action: #selector(onAddColor), for: .touchUpInside)

        lblDuration.text = "Interval: 5 s"
        lblDuration.font = .systemFont(ofSize: 14, weight: .semibold)
        lblDuration.textColor = LightstickStyle.ink
        sliderDuration.minimumValue = 1
        sliderDuration.maximumValue = 30
        sliderDuration.value = 5
        sliderDuration.tintColor = LightstickStyle.primary
        sliderDuration.addTarget(self, action: #selector(onDurationChanged), for: .valueChanged)

        addCardContent(colorCard, title: "Color Program", body: [
            tabRow, lblColorCount, seqContainer, swatches, lblHue, huePicker, btnAddColor, lblDuration, sliderDuration
        ])
        stack.addArrangedSubview(colorCard)

        // 3. Preview & Broadcast Card
        let pubCard = LightstickStyle.makeCard()
        previewBar.axis = .horizontal
        previewBar.distribution = .fillEqually
        previewBar.layer.cornerRadius = 10
        previewBar.clipsToBounds = true
        previewBar.heightAnchor.constraint(equalToConstant: 24).isActive = true

        btnBroadcast.setTitle("Broadcast to All Lightsticks", for: .normal)
        btnBroadcast.backgroundColor = LightstickStyle.primary
        btnBroadcast.setTitleColor(.white, for: .normal)
        btnBroadcast.titleLabel?.font = .systemFont(ofSize: 16, weight: .bold)
        btnBroadcast.layer.cornerRadius = 12
        btnBroadcast.heightAnchor.constraint(equalToConstant: 48).isActive = true
        btnBroadcast.addTarget(self, action: #selector(onBroadcast), for: .touchUpInside)

        lblStatus.text = "Ready (broker.emqx.io:1883)"
        lblStatus.font = .systemFont(ofSize: 12)
        lblStatus.textColor = LightstickStyle.muted
        lblStatus.textAlignment = .center

        addCardContent(pubCard, title: "Preview & Publish", body: [previewBar, btnBroadcast, lblStatus])
        stack.addArrangedSubview(pubCard)
    }

    private func addCardContent(_ card: UIView, title: String, body: [UIView]) {
        let h = UILabel()
        h.text = title
        h.font = .systemFont(ofSize: 15, weight: .bold)
        h.textColor = LightstickStyle.ink
        let s = UIStackView(arrangedSubviews: [h] + body)
        s.axis = .vertical
        s.spacing = 10
        s.translatesAutoresizingMaskIntoConstraints = false
        card.addSubview(s)
        NSLayoutConstraint.activate([
            s.topAnchor.constraint(equalTo: card.topAnchor, constant: 16),
            s.leadingAnchor.constraint(equalTo: card.leadingAnchor, constant: 16),
            s.trailingAnchor.constraint(equalTo: card.trailingAnchor, constant: -16),
            s.bottomAnchor.constraint(equalTo: card.bottomAnchor, constant: -16)
        ])
    }

    @objc private func onBack() { navigationController?.popViewController(animated: true) }
    @objc private func onSceneTap(_ sender: UIButton) { selectedScene = sender.tag; renderScenes() }
    @objc private func onSingleTab() { isSequenceMode = false; renderAll() }
    @objc private func onSeqTab() { isSequenceMode = true; renderAll() }
    @objc private func onDurationChanged() {
        durationSec = Int(round(sliderDuration.value))
        lblDuration.text = "Interval: \(durationSec) s"
    }

    @objc private func onQuickSwatch(_ sender: UIButton) {
        selectedColor = LightstickStyle.quickColors[sender.tag]
        var h: CGFloat = 0, s: CGFloat = 0, b: CGFloat = 0, a: CGFloat = 0
        selectedColor.getHue(&h, saturation: &s, brightness: &b, alpha: &a)
        let deg = Int(round(h * 360.0)) % 360
        huePicker.setHue(deg)
        lblHue.text = "\(deg)°"
        renderPreviewBar()
    }

    @objc private func onAddColor() {
        guard sequenceColors.count < 8 else { return }
        sequenceColors.append(selectedColor)
        renderSequenceRow()
        renderPreviewBar()
    }

    @objc private func onRemoveSeqColor(_ sender: UIButton) {
        guard sequenceColors.count > 1, sender.tag < sequenceColors.count else { return }
        sequenceColors.remove(at: sender.tag)
        renderSequenceRow()
        renderPreviewBar()
    }

    @objc private func onBroadcast() {
        let colors = isSequenceMode ? sequenceColors : [selectedColor]
        let hexList = colors.map { LightstickStyle.hexString(from: $0) }
        eventRev += 1
        let payloadObj: [String: Any] = [
            "rev": eventRev,
            "scene": selectedScene,
            "interval_ms": durationSec * 1000,
            "start_epoch_ms": Int64(Date().timeIntervalSince1970 * 1000) + 800,
            "colors": hexList
        ]
        guard let data = try? JSONSerialization.data(withJSONObject: payloadObj, options: []) else { return }

        lblStatus.text = "Publishing to broker.emqx.io..."
        btnBroadcast.isEnabled = false
        LightstickMqttClient.publish(payload: data) { [weak self] result in
            guard let self = self else { return }
            self.btnBroadcast.isEnabled = true
            switch result {
            case .success:
                self.lblStatus.text = "Broadcasted rev=\(self.eventRev) (\(hexList.count) colors)"
                self.lblStatus.textColor = UIColor(red: 0.09, green: 0.64, blue: 0.29, alpha: 1)
            case .failure(let err):
                self.lblStatus.text = "Failed: \(err.localizedDescription)"
                self.lblStatus.textColor = UIColor(red: 0.86, green: 0.15, blue: 0.15, alpha: 1)
            }
        }
    }

    private func renderAll() {
        renderScenes()
        btnSequence.backgroundColor = isSequenceMode ? LightstickStyle.primary : .white
        btnSequence.setTitleColor(isSequenceMode ? .white : LightstickStyle.ink, for: .normal)
        btnSingle.backgroundColor = !isSequenceMode ? LightstickStyle.primary : .white
        btnSingle.setTitleColor(!isSequenceMode ? .white : LightstickStyle.ink, for: .normal)

        seqContainer.isHidden = !isSequenceMode
        lblColorCount.isHidden = !isSequenceMode
        btnAddColor.isHidden = !isSequenceMode
        lblDuration.isHidden = !isSequenceMode
        sliderDuration.isHidden = !isSequenceMode

        renderSequenceRow()
        renderPreviewBar()
    }

    private func renderScenes() {
        for (idx, b) in sceneButtons.enumerated() {
            let active = (idx == selectedScene)
            b.backgroundColor = active ? LightstickStyle.primary : .white
            b.setTitleColor(active ? .white : LightstickStyle.ink, for: .normal)
        }
    }

    private func renderSequenceRow() {
        seqContainer.arrangedSubviews.forEach { $0.removeFromSuperview() }
        lblColorCount.text = "Colors: \(sequenceColors.count)/8 (tap to remove)"
        for (idx, col) in sequenceColors.enumerated() {
            let b = UIButton(type: .custom)
            b.tag = idx
            b.backgroundColor = col
            b.layer.cornerRadius = 16
            b.widthAnchor.constraint(equalToConstant: 32).isActive = true
            b.heightAnchor.constraint(equalToConstant: 32).isActive = true
            b.addTarget(self, action: #selector(onRemoveSeqColor(_:)), for: .touchUpInside)
            seqContainer.addArrangedSubview(b)
        }
        seqContainer.addArrangedSubview(UIView())
    }

    private func renderPreviewBar() {
        previewBar.arrangedSubviews.forEach { $0.removeFromSuperview() }
        let list = isSequenceMode ? sequenceColors : [selectedColor]
        for col in list {
            let v = UIView()
            v.backgroundColor = col
            previewBar.addArrangedSubview(v)
        }
    }
}
