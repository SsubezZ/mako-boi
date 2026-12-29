mako(5)

# NAME

mako - configuration file

# DESCRIPTION

The config file is located at *~/.config/mako/config* or at
*$XDG\_CONFIG\_HOME/mako/config*. Option lines can be specified to configure
mako like so:

	key=value

Empty lines and lines that begin with # are ignored.

# GLOBAL CONFIGURATION OPTIONS

*max-history*=_n_
	Set maximum number of expired notifications to keep in the history
	buffer to _n_. If the buffer is full, newly expired notifications
	replace the oldest ones. If 0, history is disabled.

	Default: 5

*sort*=_+/-time_ | _+/-priority_
	Sorts incoming notifications by time and/or priority in ascending(+)
	or descending(-) order.

	Default: -time

*include*=_config path_
	Includes a config at the specified path. The path must be absolute
	or otherwise start with ~/.

	Default: none

# NOTIFICATION CENTER

The notification center is a dedicated surface which lists active
notifications, followed by timed-out notifications which are still in the
history buffer. Dismissed notifications are removed immediately and are
never kept in history. When the last active notification is dismissed, the
history buffer is cleared as well. While the center is open, notifications
are drawn in it instead of as separate toasts.

Transient notifications are never shown in the center or added to its
history. While the center is open, a transient notification is shown as a
toast at the opposite anchor instead. Horizontal opposites are preferred, so
for example a center anchored at _top-right_ puts transients at _top-left_,
and a center anchored at _center-right_ puts them at _center-left_. Anchors
without a horizontal component are flipped vertically, so _top-center_ maps
to _bottom-center_. An _app-name_ criteria section which explicitly sets
_anchor_ overrides this placement. If the center is anchored at _center_, or
a transient arrives while the center is closed, the notification uses its
normal anchor.

The center can be controlled at runtime with *makoctl*(1), or over D-Bus via
the _SetCenterVisible_ method and the _CenterVisible_ property. While the
center is open, pressing Escape closes it and Shift+C dismisses all
notifications, clears the history buffer and closes the center.

*center*=0|1
	Open the notification center at startup.

	Default: 0

*center-show-history*=0|1
	Include timed-out notifications from the history buffer in the center.
	The number of such notifications is bounded by _max-history_. When
	disabled, timed-out notifications are discarded instead of being added
	to the history buffer.

	Default: 1

*center-close-on-empty*=0|1
	Close the center when its last active notification is dismissed while the
	center is open.

	Default: 0

*center-label*=text
	Text shown at the left of the center header. Pango markup is supported
	when _center-markup_ is enabled.

	Default: Notifications

*center-dismiss-label*=text
	Label of the header button which dismisses all notifications and clears
	the history buffer. Pango markup is supported when _center-markup_ is
	enabled.

	Default: Dismiss

*center-label-margin*=_directional_
	Margin around the center header label. See *DIRECTIONAL VALUES*.

	Default: 0

*center-dismiss-button-margin*=_directional_
	Margin around the center header dismiss button. Does not affect the
	button's clickable area. See *DIRECTIONAL VALUES*.

	Default: 0

*center-header-spacing*=px
	Space between the center header and the notification list.

	Default: 8

*center-item-spacing*=px
	Space between notifications shown in the center. Applied only between
	rows, not before the first or after the last.

	Default: 0

*center-scroll-step*=px
	Scroll distance for one wheel step in the center.

	Default: 40

*center-fit-height*=0|1
	Stretch the center to the full available height. When enabled,
	_center-height_ is ignored and both vertical edges are anchored.

	Default: 0

*center-full-height*=0|1
	Alias for _center-fit-height_. Stretch the center to the full available
	height, ignoring _center-height_.

	Default: 0

*center-auto-width*=0|1
	Ignore _center-width_ and size the center to the global notification
	_width_ plus _center-padding_ and _center-border-size_. Notifications are
	fitted to this width inside the center, even when an _app-name_ criteria
	section sets a different _width_ for their toasts.

	Default: 0

The center is configured with its own style. Any *STYLE OPTIONS* may be used
with a _center-_ prefix. The most relevant ones are listed below.

*center-width*=px
	Center width. Ignored when _center-auto-width_ is enabled.

	Default: 400

*center-height*=px
	Center height.

	Default: 600

*center-anchor*=position
	Center position on the output. Accepts the same values as _anchor_.

	Default: top-right

*center-layer*=layer
	Center layer. Accepts the same values as _layer_.

	Default: overlay

*center-output*=name
	Output on which to show the center. If empty, the focused output is used.

	Default: ""

*center-outer-margin*=_directional_
	Margin outside the center surface. See *DIRECTIONAL VALUES*.

	Default: 0

*center-exclusive-zone*=zone
	Layer surface exclusive zone for the center. Use -1 to ignore other
	exclusive zones.

	Default: 0

*fullscreen-ignore-exclusive-zone*=0|1
	Temporarily use an exclusive zone of -1 on all mako surfaces (toasts,
	center, and center backdrop) while a fullscreen window is focused, so
	they ignore other layers' exclusive zones such as a status bar and
	extend to the output edges. Only the output containing the fullscreen
	window is affected. Requires the compositor to support
	_zwlr-foreign-toplevel-manager-unstable-v1_ version 2 or newer.

	Default: 1

*center-margin*=_directional_
	Margin around the list of notification cards inside the center. The
	left and right margins inset the rows, while the top and bottom margins
	surround the first and last row.

	Default: 10

*center-padding*=_directional_
	Padding inside the center surface. This is independent of
	_center-border-radius_.

	Default: 10

*center-border-size*=px
*center-border-color*=color
*center-border-radius*=_directional_
	Border and rounded corners of the center surface.

	Defaults: 2, #4C7899FF, 8

*center-background-color*=color
*center-text-color*=color
*center-font*=font
	Background, header text color and font for the center.

	Defaults: #1E1E2EDD, #FFFFFFFF, sans 11

The header Dismiss button uses the same styling as notification action
buttons, with the following _center-_ prefixed options:
_action-button-background-color_, _action-button-text-color_,
_action-button-padding_, _action-button-spacing_, _action-button-radius_,
_action-button-border-color_, _action-button-border-size_,
_action-button-text-alignment_, _action-button-hover-background-color_,
_action-button-hover-text-color_, _action-button-hover-border-color_ and
_action-button-hover-pointer_. Their defaults match the unprefixed action
button options.

# BINDING OPTIONS

Bindings allow one to perform an action when an event is triggered. Pointer
bindings run on button release, and touch bindings run on touch release. If
action buttons are rendered, clicking or tapping a button invokes that action
directly and overrides the configured binding; the binding still applies to
clicks anywhere else on the notification.

Supported options:

*on-button-left*=_action_
	Performs the action when the left pointer button is released.

	Default: invoke-default-action

*on-button-middle*=_action_
	Performs the action when the middle pointer button is released.

	Default: none

*on-button-right*=_action_
	Performs the action when the right pointer button is released.

	Default: dismiss

*on-touch*=_action_
	Performs the action when tapped via a touch device.

	Default: dismiss

*on-notify*=_action_
	Performs the action when the notification is opened.

	Default: none

Supported actions:

*none*
	Do nothing.

*dismiss*
	Dismiss the current notification. Dismissed notifications are always
	discarded and are never added to history.

*dismiss-all*
	Dismiss all notifications. Dismissed notifications are always discarded.

*dismiss-group*
	Dismiss notifications in the current group.

*invoke-action* <action>
	Invoke the named action on the notification.

	An xdg-activation token will be sent to the client, allowing the client to
	request focus from the compositor. The compositor must support the
	xdg_activation_v1 protocol and allow the focus request for the following
	example to work correctly:

	```
	[app-name="some-app-id" actionable]
	on-button-left=invoke-action mail-reply-sender
	```

*invoke-default-action*
	Invoke the default action on the notification.

*exec* <command>
	Execute a shell command.

	The command will be executed in a POSIX shell. The shell variable _id_ will
	be set to the notification ID. For example, the following option will
	display an interactive action menu on middle click:

	```
	on-button-middle=exec makoctl menu -n "$id" -- wmenu -p 'Select action: '
	```

	The following option will play a sound when a new notification is opened:

	```
	on-notify=exec mpv /usr/share/sounds/freedesktop/stereo/message.oga
	```

# STYLE OPTIONS

*font*=_font_
	Set font to _font_, as a Pango font description. For more information on
	Pango font descriptions, see:
	https://docs.gtk.org/Pango/type_func.FontDescription.from_string.html#description

	Default: monospace 10

*background-color*=_color_
	Set background color to _color_. See *COLORS* for more information.

	Default: #285577FF

*text-color*=_color_
	Set text color to _color_. See *COLORS* for more information.

	Default: #FFFFFFFF

*width*=_px_
	Set width of notification popups.

	Default: 300

*height*=_px_
	Set maximum height of notification popups. Notifications whose text takes
	up less space are shrunk to fit. This limits each popup individually; the
	whole stack is limited to the output height and can be scrolled.

	Default: 100

*outer-margin*=_directional_
	Set outer-margin of each edge to the size specified by _directional_. See
	*DIRECTIONAL VALUES* for more information.
	This margin applies to the outside of the whole notification list.

	Default: 0

*exclusive-zone*=_zone_
	Set the layer surface's exclusive zone. A value of 0 reserves no space,
	but still respects the exclusive zones of other layer surfaces such as
	panels. A value of 1 avoids the one-pixel gap that some compositors leave
	for zero-zone layer surfaces. A negative value makes mako ignore those
	zones, so _margin=0_ and _outer-margin=0_ can put notifications flush
	against the screen edge.

	Note that _margin_ and _outer-margin_ are applied inside the layer
	surface; they cannot remove a gap imposed by the compositor.

	Default: 0

*margin*=_directional_
	Set margin of each edge to the size specified by _directional_. See
	*DIRECTIONAL VALUES* for more information.
	This margin applies to each individual notification.
	Note that it applies in addition to outer-margin, meaning first and last
	notifications will use the sum of both margins.

	Default: 10

*padding*=_directional_
	Set padding on each side to the size specified by _directional_. See
	*DIRECTIONAL VALUES* for more information.

	Default: 5

*border-size*=_px_
	Set popup border size to _px_ pixels.

	Default: 2

*border-color*=_color_
	Set popup border color to _color_. See *COLORS* for more information.
	A transparent or semi-transparent border can look like a gap when the
	notification is flush against the screen edge.

	Default: #4C7899FF

*border-radius*=_directional_
	Set popup corner radius on each side to the size specified by _directional_. See
	*DIRECTIONAL VALUES* for more information.

	Default: 0

*progress-color*=[over|source] _color_
	Set popup progress indicator color to _color_. See *COLOR* for more
	information. To draw the progress indicator on top of the background
	color, use the *over* attribute. To replace the background color, use
	the *source* attribute (this can be useful when the notification is
	semi-transparent).

	Progress can be indicated in a notification by setting a hint, "value"
	to an integer between 0 and 100 inclusive. A value of 0 shows only the
	full-width track, so an empty progress bar remains visible.

	Default: over #5588AAFF

*progress-full-color*=_color_
	Color of the full-width track drawn behind *progress-color*, so the
	unfilled portion of the bar is visible. See *COLORS* for more
	information.

	Default: #00000080

*progress-height*=_px_
	Height of the progress bar, drawn between the notification text and the
	action buttons.

	Default: 4

*progress-radius*=_px_
	Corner radius of the progress bar.

	Default: 0

*progress-spacing*=_px_
	Space between the text and the progress bar, and between the progress
	bar and the action buttons.

	Default: 5

*icons*=0|1
	Show icons in notifications.

	Default: 1

*max-icon-size*=_px_
	Set maximum icon size to _px_ pixels.

	Default: 64

*icon-path*=_path_\[:_path_...\]
	Paths to search for icons when a notification specifies a name instead
	of a full path. Colon-delimited. This approximates the search algorithm
	used by the XDG Icon Theme Specification, but does not support any of
	the theme metadata. Therefore, if you want to search parent themes,
	you'll need to add them to the path manually.

	The path should be the root of the icon theme, the categories and
	resolutions will be searched for the most appropriate match.

	/usr/share/icons/hicolor and /usr/share/pixmaps are always searched.

	Default: ""

*icon-location*=_position_
	Position of the icon relative to the displayed text. Valid options are
	_left_, _right_, _top_ and _bottom_.

	Default: left

*icon-radius*=_px_
	Sets icon corner radius to _px_ pixels.

	Default: 0

*markup*=0|1
	If 1, enable Pango markup. If 0, disable Pango markup. If enabled, Pango
	markup will be interpreted in your format specifier and in the body of
	notifications.

	Default: 1

*actions*=0|1
	Applications may request an action to be associated with activating a
	notification. Disabling this will cause mako to ignore these requests.

	Default: 1

*action-buttons*=0|1
	Render each notification action as a clickable button below the
	notification text. Left-clicking a button (or tapping it) invokes that
	action and dismisses the notification. Requires *actions* to be enabled.

	Default: 1

*action-button-background-color*=_color_
	Background color of action buttons. See *COLORS* for more information.

	Default: #4C7899FF

*action-button-text-color*=_color_
	Text color of action buttons. See *COLORS* for more information.

	Default: #FFFFFFFF

*action-button-padding*=_directional_
	Padding inside each action button, and the minimum space between the
	button label and its edges. See *DIRECTIONAL VALUES* for more information.

	Default: 3 8

*action-button-spacing*=_px_
	Space between adjacent action buttons, and between the text and the
	action buttons.

	Default: 5

*action-button-radius*=_px_
	Corner radius of action buttons.

	Default: 3

*action-button-border-color*=_color_
	Border color of action buttons. See *COLORS* for more information. Only
	used when *action-button-border-size* is greater than zero.

	Default: #4C7899FF

*action-button-border-size*=_px_
	Border size of action buttons. The border is drawn inside the button.

	Default: 0

*action-button-text-alignment*=left|center|right
	Alignment of labels inside action buttons.

	Default: center

*action-button-hover-background-color*=_color_
	Background color of an action button while the pointer is over it. See
	*COLORS* for more information.

	Default: #5D8CAEFF

*action-button-hover-text-color*=_color_
	Label color of an action button while the pointer is over it.

	Default: #FFFFFFFF

*action-button-hover-border-color*=_color_
	Border color of an action button while the pointer is over it. Only used
	when *action-button-border-size* is greater than zero.

	Default: #5D8CAEFF

*action-button-hover-pointer*=0|1
	Show a pointer cursor while the pointer is over an action button.

	Default: 1

*history*=0|1
	If set, mako will save notifications that have reached their timeout
	into the history buffer instead of immediately deleting them.
	_max-history_ determines the size of the history buffer. Dismissed
	notifications are always discarded and are never saved in history.

	Default: 1

*format*=_format_
	Set notification format string to _format_. See *FORMAT SPECIFIERS* for
	more information. To change this for grouped notifications, set it within
	a _grouped_ criteria.

	Leading and trailing lines which are empty after formatting are removed,
	so a missing summary or body doesn't leave blank space.

	Default: <b>%s</b>\\n%b++
Default when grouped: (%g) <b>%s</b>\\n%b

*text-alignment*=left|center|right
	Set notification text alignment.

	Default: left

*default-timeout*=_timeout_
	Set the default timeout to _timeout_ in milliseconds. To disable the
	timeout, set it to zero. A notification's timeout is paused while the
	pointer is over it, regardless of whether it has action buttons; the
	remaining time resumes when the pointer leaves.

	Default: 0

*ignore-timeout*=0|1
	If set, mako will ignore the expire timeout sent by notifications and use
	the one provided by _default-timeout_ instead.

	Default: 0

*group-by*=_field[,field,...]_
	A comma-separated list of criteria fields that will be compared to other
	visible notifications to determine if this one should form a group with
	them. All listed criteria must be exactly equal for two notifications to
	group.

	Default: none

*max-visible*=_n_
	Set maximum number of visible notifications to _n_. Older notifications
	beyond this limit are hidden behind a placeholder. If -1, every
	notification is shown and the toast area scrolls when it is taller than
	the output. The mouse wheel scrolls the toast area while the pointer is
	over it.

	Default: -1 (unlimited)

*output*=_name_
	Show notifications on the specified output. If empty, notifications will
	appear on the focused output.

	Requires the compositor to support the Wayland protocol
	xdg-output-unstable-v1 version 2.

	Default: ""

*layer*=_layer_
	Arrange mako at the specified layer, relative to normal windows. Supported
	values are _background_, _bottom_, _top_, and _overlay_. Using _overlay_
	will cause notifications to be displayed above fullscreen windows, though
	this may also occur at _top_ depending on your compositor.

	Default: overlay

*anchor*=_position_
	Show notifications at the specified position on the output. Supported values
	are _top-right_, _top-center_, _top-left_, _bottom-right_, _bottom-center_,
	_bottom-left_, _center-right_, _center-left_ and _center_.

	Default: top-right

# CRITERIA

In addition to the set of options at the top of the file, the config file may
contain zero or more sections, each containing any combination of the
*BINDING OPTIONS* and *STYLE OPTIONS*. The sections, called criteria, are
defined with an INI-like square bracket syntax. The brackets may contain any
number of fields, like so:

	\[field=value field2=value2 ...\]

When a notification is received, it will be compared to the fields defined in
each criteria. If all of the fields match, the style options within will be
applied to the notification. Fields not included in the criteria are not
considered during the match. A notification may match any number of criteria.
This matching occurs in the order the criteria are defined in the config file,
meaning that if multiple criteria match a notification, the last occurrence of
any given style option will "win".

The following fields are available in criteria:

- _app-name_ (string)
- _app-icon_ (string)
- _summary_ (string): exact match on the summary of the notification. This
  field conflicts with _summary~_.
- _summary~_ (string): a POSIX extended regular expression match on the summary
  of the notification. This field conflicts with _summary_.
- _body_ (string): an exact match on the body of the notification. This field
  conflicts with _body~_.
- _body~_ (string): a POSIX extended regular expression match on the body of
  the notification. This field conflicts with _body_.
- _urgency_ (one of "low", "normal", "critical")
- _category_ (string)
- _desktop-entry_ (string)
- _actionable_ (boolean)
- _expiring_ (boolean)
- _mode_ (string): only apply style options in this section if the provided
  mode is currently enabled. For more information about modes, see the _MODES_
  section.

The following fields are also available to match on a second pass based on
where previous style options decided to place each notification:

- _grouped_ (boolean): whether the notification is grouped with any others.
- _group-index_ (int): the notification's index within its group, or -1 if it
  is not grouped.
- _hidden_ (boolean): special field which defines the style for the placeholder
  shown when the number of notifications or groups exceeds _max-visible_.
- _output_ (string): which output the notification was sorted onto. See the
  _output_ style option for possible values.
- _anchor_ (string): which position on the output the notification was assigned
  to. See the _anchor_ style option for possible values.

There are only two passes performed on each notification, so the second-pass
criteria are not allowed to reposition the notification.

If a field's value contains special characters, they may be escaped with a
backslash, or quoted:

	\[app-name="Google Chrome"\]

	\[app-name=Google\\ Chrome\]

Quotes within quotes may also be escaped, and a literal backslash may be
specified as \\\\. No spaces are allowed around the equal sign. Escaping equal
signs within values is unnecessary.

Additionally, boolean values may be specified using any of true/false, 0/1, or
as bare words:

	\[actionable=true\] \[actionable=1\] \[actionable\]

	\[actionable=false\] \[actionable=0\] \[!actionable\]

There are three criteria always present at the front of the list:
- An empty criteria which matches all notifications and contains the defaults
  for all style options, overwritten with any configured in the global section.
- \[grouped\], which sets the default *format* for grouped notifications and
  sets them *invisible*.
- \[group-index=0\], which makes the first member of each group visible again.

These options can be overridden by simply defining the criteria yourself and
overriding them.

There are some rules restricting what can be configured depending on what is
being matched by a given criteria. Criteria matching _grouped_ or _group-index_
are not allowed to change the _anchor_, _output_, or _group-by_, as this would
invalidate the grouping. Grouping is only performed once rather than
recursively, to avoid the potential for infinite loops.

# CRITERIA-ONLY STYLE OPTIONS

Some style options are not useful in the global context and therefore have no
associated command-line option.

*invisible*=0|1
	Whether this notification should be invisible even if it is above the
	_max-visible_ cutoff. This is used primarily for hiding members of groups.
	If you want to make more than the first group member visible, turn this
	option off within a _group-index_ criteria. This only affects toasts; the
	notification center always shows notifications.

	Default: 0

# COLORS

Colors can be specified as _#RRGGBB_ or _#RRGGBBAA_.

# DIRECTIONAL VALUES

Some options set values that affect all four edges of a notification. These
options can be specified in several different ways, depending on how much
control over each edge is desired:

- A single value will apply to all four edges.
- Two values will set vertical and horizontal edges separately.
- Three will set top, horizontal, and bottom edges separately.
- Four will set top, right, bottom, and left edges separately.

When specifying multiple values, they should be comma-separated. For example,
this would set the top margin to 10, left and right to 20, and bottom to five:

```
margin = 10,20,5
```

# FORMAT SPECIFIERS

Format specification works similarly to *printf*(3), but with a different set of
specifiers.

*%%*	Literal "%"

*\\\\*	Literal "\\"

*\\n*	New Line

## For notifications

*%a*	Application name

*%s*	Notification summary

*%b*	Notification body

*%g*	Number of notifications in the current group

*%i*	Notification id

## For the hidden notifications placeholder

*%h*	Number of hidden notifications

*%t*	Total number of notifications

# MODES

mako supports applying style options conditionally via modes. A configuration
section with a _mode_ criteria will only be applied if the current mode
matches. **makoctl**(1) can be used to change the current mode.

The initial list of modes contains a single mode called "default". This is
deprecated, in a future version the initial list of modes will be empty.

For example, to hide all notifications if the mode "do-not-disturb" is
enabled:

```
[mode=do-not-disturb]
invisible=1
```

_makoctl mode -a do-not-disturb_ will hide all notifications,
_makoctl mode -r do-not-disturb_ will show them again.

# AUTHORS

Maintained by Simon Ser <contact@emersion.fr>, who is assisted by other
open-source contributors. For more information about mako development, see
https://github.com/emersion/mako.

# SEE ALSO

*mako*(1) *makoctl*(1)
