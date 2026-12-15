import Foundation
import Network

/// Minimal MQTT 3.1.1 client over TCP (iOS 12+ Network.framework, zero external pods).
/// Used by OrganizerEventViewController to publish Event JSON to broker.emqx.io:1883.
final class LightstickMqttClient {
    static func publish(
        host: String = "broker.emqx.io",
        port: UInt16 = 1883,
        topic: String = "lightstick/event/v1/broadcast",
        payload: Data,
        completion: @escaping (Result<Void, Error>) -> Void
    ) {
        let queue = DispatchQueue(label: "com.lumina.mqtt.publish")
        let nwPort = NWEndpoint.Port(rawValue: port) ?? 1883
        let conn = NWConnection(host: NWEndpoint.Host(host), port: nwPort, using: .tcp)
        var finished = false

        func finish(_ result: Result<Void, Error>) {
            guard !finished else { return }
            finished = true
            conn.cancel()
            DispatchQueue.main.async {
                completion(result)
            }
        }

        // 8-second overall timeout
        queue.asyncAfter(deadline: .now() + 8.0) {
            finish(.failure(NSError(domain: "LightstickMqtt", code: -1, userInfo: [NSLocalizedDescriptionKey: "MQTT publish timed out"])))
        }

        conn.stateUpdateHandler = { state in
            switch state {
            case .ready:
                let clientId = "lumina-ios-\(Int(Date().timeIntervalSince1970) % 100000)"
                let connectPkt = buildConnectPacket(clientId: clientId)
                conn.send(content: connectPkt, completion: .contentProcessed { err in
                    if let err = err {
                        finish(.failure(err))
                        return
                    }
                    // Wait for CONNACK (4 bytes)
                    conn.receive(minimumIncompleteLength: 4, maximumLength: 64) { data, _, _, recErr in
                        if let recErr = recErr {
                            finish(.failure(recErr))
                            return
                        }
                        guard let data = data, data.count >= 4, data[0] == 0x20, data[3] == 0x00 else {
                            finish(.failure(NSError(domain: "LightstickMqtt", code: -2, userInfo: [NSLocalizedDescriptionKey: "MQTT CONNACK rejected"])))
                            return
                        }
                        let pubPkt = buildPublishPacket(topic: topic, payload: payload, packetId: 1)
                        conn.send(content: pubPkt, completion: .contentProcessed { pubErr in
                            if let pubErr = pubErr {
                                finish(.failure(pubErr))
                                return
                            }
                            // Wait for PUBACK (QoS 1)
                            conn.receive(minimumIncompleteLength: 4, maximumLength: 64) { ackData, _, _, ackErr in
                                if let ackErr = ackErr {
                                    finish(.failure(ackErr))
                                    return
                                }
                                guard let ackData = ackData, ackData.count >= 4, ackData[0] == 0x40 else {
                                    finish(.failure(NSError(domain: "LightstickMqtt", code: -3, userInfo: [NSLocalizedDescriptionKey: "MQTT PUBACK missing"])))
                                    return
                                }
                                let discPkt = Data([0xE0, 0x00])
                                conn.send(content: discPkt, completion: .contentProcessed { _ in
                                    finish(.success(()))
                                })
                            }
                        })
                    }
                })
            case .failed(let err):
                finish(.failure(err))
            default:
                break
            }
        }

        conn.start(queue: queue)
    }

    private static func appendUtf8(_ buf: inout Data, _ str: String) {
        let bytes = Array(str.utf8)
        buf.append(UInt8((bytes.count >> 8) & 0xFF))
        buf.append(UInt8(bytes.count & 0xFF))
        buf.append(contentsOf: bytes)
    }

    private static func appendRemainingLength(_ buf: inout Data, _ length: Int) {
        var len = length
        repeat {
            var digit = UInt8(len % 128)
            len /= 128
            if len > 0 { digit |= 0x80 }
            buf.append(digit)
        } while len > 0
    }

    private static func buildConnectPacket(clientId: String) -> Data {
        var body = Data()
        appendUtf8(&body, "MQTT")
        body.append(0x04) // MQTT 3.1.1
        body.append(0x02) // Clean session
        body.append(0x00) // Keep alive MSB
        body.append(0x1E) // Keep alive 30s
        appendUtf8(&body, clientId)

        var pkt = Data([0x10])
        appendRemainingLength(&pkt, body.count)
        pkt.append(body)
        return pkt
    }

    private static func buildPublishPacket(topic: String, payload: Data, packetId: UInt16) -> Data {
        var body = Data()
        appendUtf8(&body, topic)
        body.append(UInt8((packetId >> 8) & 0xFF))
        body.append(UInt8(packetId & 0xFF))
        body.append(payload)

        var pkt = Data([0x32]) // PUBLISH QoS 1
        appendRemainingLength(&pkt, body.count)
        pkt.append(body)
        return pkt
    }
}
