#if RFID_REMOTE_PUSH
import UIKit
import UserNotifications

@MainActor
final class PushRegistration: NSObject, UIApplicationDelegate {
    static let didRegister = Notification.Name("lending-push-token")
    static private(set) var token: String?

    static func register() {
        UIApplication.shared.registerForRemoteNotifications()
    }

    func application(_ application: UIApplication, didRegisterForRemoteNotificationsWithDeviceToken deviceToken: Data) {
        Self.token = deviceToken.map { String(format: "%02x", $0) }.joined()
        NotificationCenter.default.post(name: Self.didRegister, object: nil)
    }
}
#endif
