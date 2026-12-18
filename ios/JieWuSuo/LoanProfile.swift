import Foundation

struct LoanProfile: Decodable {
    let name: String
    let items: [LoanItem]
}
