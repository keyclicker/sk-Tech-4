fx test_fx {
	bindto "origin"

	{
		name		"flash"
		delay		0.5
		duration	2
		fadeIn		0.1
		fadeOut		0.2
		light		"_white", 1, 0.5, 0.25, 100
		offset		1, 2, 3
	}
	{
		delay		0
		restart		1
		particle	"test_smoke.prt"
		axis		0, 0, 1
	}
}
