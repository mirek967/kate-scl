# Copyright 2026
# Distributed under the terms of the MIT license

EAPI=8

inherit cmake

DESCRIPTION="Siemens SCL support for Kate: highlighting, indentation, formatting, syntax checking"
HOMEPAGE="https://example.invalid/kate-scl"
SRC_URI="kate-scl-${PV}.tar.gz"
S="${WORKDIR}/kate-scl"

LICENSE="MIT"
SLOT="0"
KEYWORDS="~amd64"
IUSE="+plugin test"
RESTRICT="fetch !test? ( test )"

DEPEND="
	dev-qt/qtbase:6
	plugin? (
		kde-frameworks/ktexteditor:6
		kde-frameworks/ki18n:6
		kde-frameworks/kcoreaddons:6
	)
"
RDEPEND="${DEPEND}"
BDEPEND="plugin? ( kde-frameworks/extra-cmake-modules:0 )"

pkg_nofetch() {
	einfo "Copy kate-scl-${PV}.tar.gz to your DISTDIR (usually /var/cache/distfiles)."
}

src_configure() {
	local mycmakeargs=(
		-DBUILD_KATE_PLUGIN=$(usex plugin)
		-DBUILD_TESTING=$(usex test)
	)
	cmake_src_configure
}

pkg_postinst() {
	elog "Restart Kate, then enable the plugin in Settings > Configure Kate > Plugins > 'SCL Checker'."
	elog "Format SCL: Tools > Scripts > SCL (Ctrl+Alt+F)."
}
