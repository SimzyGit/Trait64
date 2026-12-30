# Le dépôt sert lui-même de « tap » : voir docs/STORES.md.
cask "trait64" do
  arch arm: "arm64", intel: "x86_64"

  version "1.14.1"
  sha256 arm:   "a25501f80096ddc7d5aaeb24151788d6d2b5a42de019484188a3b0c4de7060f5",
         intel: "bbddc06b3291354b8c3d932da23772225257573861d4c884f5d0c82c3ecd8646"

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
