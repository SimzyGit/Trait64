# Le dépôt sert lui-même de « tap » : voir docs/STORES.md.
cask "trait64" do
  arch arm: "arm64", intel: "x86_64"

  version "1.17.1"
  sha256 arm:   "ac48fdc092a3e2bb932a27886147feb76287678c3a4c4a47c127a30400437ce3",
         intel: "cae7bc845959f35aed2c4fd8257ed4f7c116d8cc3513a28ea78d894fadebfb7a"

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
