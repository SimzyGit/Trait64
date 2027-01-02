# Le dépôt sert lui-même de « tap » : voir docs/STORES.md.
cask "trait64" do
  arch arm: "arm64", intel: "x86_64"

  version "1.20.0"
  sha256 arm:   "4f8b4e1e44c9304ce0106146c4eb92adaaff49ecc33c6adbe9b0d89334835449",
         intel: "7b2c2a04d11f2f1eab71600dd532bf3df5549f551466ddf4cbd2bbb61faeaffb"

  url "https://github.com/SimzyGit/Trait64/releases/download/v#{version}/Trait64-#{version}-macos-#{arch}.dmg"
  name "Trait64"
  desc "Free chess database, analysis and training"
  homepage "https://github.com/SimzyGit/Trait64"

  app "trait64.app"

  caveats <<~EOS
    Trait64 is not signed with an Apple certificate: the first time, right-click
    the application and choose Open.
  EOS
end
