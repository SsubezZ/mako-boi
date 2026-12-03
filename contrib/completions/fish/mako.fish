function complete_outputs
    if string length -q "$SWAYSOCK"; and command -sq jq
        swaymsg -t get_outputs | jq -r '.[] | select(.active) | "\(.name)\t\(.make) \(.model)"'
    else
        return 1
    end
end

complete -c mako -s h -l help -d 'Show help and exit'
complete -c mako -s c -l config -d 'Path to config file' -r
complete -c mako -l center -d 'Open the notification center at startup' -xa '1 0'
complete -c mako -l center-fit-height -d 'Fit the center to the available height' -xa '1 0'
complete -c mako -l center-full-height -d 'Alias for center-fit-height' -xa '1 0'
complete -c mako -l center-auto-width -d 'Size the center to notification content' -xa '1 0'
complete -c mako -l center-show-history -d 'Show timed-out notifications in the center' -xa '1 0'
complete -c mako -l center-close-on-empty -d 'Close the center when its last notification is dismissed' -xa '1 0'
complete -c mako -l center-label -d 'Center header label' -x
complete -c mako -l center-dismiss-label -d 'Center dismiss button label' -x
complete -c mako -l center-label-margin -d 'Margin around the center header label' -x
complete -c mako -l center-dismiss-button-margin -d 'Margin around the center dismiss button' -x
complete -c mako -l center-header-spacing -d 'Space below the center header in px' -x
complete -c mako -l center-item-spacing -d 'Space between center notifications in px' -x
complete -c mako -l center-scroll-step -d 'Center scroll step in px' -x
complete -c mako -l center-width -d 'Center width' -x
complete -c mako -l center-height -d 'Center height in px' -x
complete -c mako -l center-anchor -d 'Center position on output' -x
complete -c mako -l center-layer -d 'Center layer' -x
complete -c mako -l center-output -d 'Output on which to show the center' -xa '(complete_outputs)'
complete -c mako -l center-outer-margin -d 'Center outer margin values in px' -x
complete -c mako -l center-exclusive-zone -d 'Center layer surface exclusive zone' -x
complete -c mako -l center-margin -d 'Center notification margin values in px' -x
complete -c mako -l center-padding -d 'Center padding values in px' -x
complete -c mako -l center-background-color -d 'Center background color' -x
complete -c mako -l center-text-color -d 'Center header text color' -x
complete -c mako -l center-border-color -d 'Center border color' -x
complete -c mako -l center-border-size -d 'Center border size in px' -x
complete -c mako -l center-border-radius -d 'Center border radius values in px' -x
complete -c mako -l center-dismiss-button-background-color -d 'Center dismiss button background color' -x
complete -c mako -l center-dismiss-button-text-color -d 'Center dismiss button text color' -x
complete -c mako -l center-dismiss-button-padding -d 'Center dismiss button padding values' -x
complete -c mako -l center-dismiss-button-spacing -d 'Center dismiss button spacing' -x
complete -c mako -l center-dismiss-button-radius -d 'Center dismiss button radius' -x
complete -c mako -l center-dismiss-button-border-color -d 'Center dismiss button border color' -x
complete -c mako -l center-dismiss-button-border-size -d 'Center dismiss button border size' -x
complete -c mako -l center-dismiss-button-text-alignment -d 'Center dismiss button text alignment' -x
complete -c mako -l center-dismiss-button-hover-background-color -d 'Center dismiss button hover background color' -x
complete -c mako -l center-dismiss-button-hover-text-color -d 'Center dismiss button hover text color' -x
complete -c mako -l center-dismiss-button-hover-border-color -d 'Center dismiss button hover border color' -x
complete -c mako -l center-dismiss-button-hover-pointer -d 'Show pointer over center dismiss button' -xa '1 0'
complete -c mako -l font -d 'Font family and size' -x
complete -c mako -l background-color -d 'Background color in #RRGGBB[AA]' -x
complete -c mako -l text-color -d 'Text color in #RRGGBB[AA]' -x
complete -c mako -l width -d 'Notification width in px' -x
complete -c mako -l height -d 'Max notification height in px' -x
complete -c mako -l outer-margin -d 'Outer margin values in px, comma separated' -x
complete -c mako -l exclusive-zone -d 'Layer surface exclusive zone; -1 ignores other zones' -x
complete -c mako -l margin -d 'Margin values in px, comma separated' -x
complete -c mako -l padding -d 'Padding values in px, comma separated' -x
complete -c mako -l border-size -d 'Border size in px' -x
complete -c mako -l border-color -d 'Border color in #RRGGBB[AA]' -x
complete -c mako -l border-radius -d 'Border radius values in px,comma separated' -x
complete -c mako -l progress-color -d 'Progress color indicator' -x
complete -c mako -l progress-full-color -d 'Full progress track color' -x
complete -c mako -l progress-height -d 'Progress bar height in px' -x
complete -c mako -l progress-radius -d 'Progress bar corner radius in px' -x
complete -c mako -l progress-spacing -d 'Space around the progress bar in px' -x
complete -c mako -l action-button-hover-background-color -d 'Action button hover background color' -x
complete -c mako -l action-button-hover-text-color -d 'Action button hover text color' -x
complete -c mako -l action-button-hover-border-color -d 'Action button hover border color' -x
complete -c mako -l action-button-hover-pointer -d 'Show pointer on hovered action buttons' -xa "1 0"
complete -c mako -l icons -d 'Show icons or not' -xa "1 0"
complete -c mako -l icon-path -d 'Icon search path, colon delimited' -r
complete -c mako -l max-icon-size -d 'Max icon size in px' -x
complete -c mako -l icon-radius -d 'Icon corner radius value in px' -x
complete -c mako -l markup -d 'Enable markup or not' -xa "1 0"
complete -c mako -l actions -d 'Enable actions or not' -xa "1 0"
complete -c mako -l format -d 'Format string' -x
complete -c mako -l hidden-format -d 'Hidden format string' -x
complete -c mako -l max-visible -d 'Max visible notifications' -x
complete -c mako -l max-history -d 'Max size of history buffer' -x
complete -c mako -l history -d 'Add expired notifications to history' -xa "1 0"
complete -c mako -l sort -d 'Set notification sorting method' -x
complete -c mako -l default-timeout -d 'Notification timeout in ms' -x
complete -c mako -l ignore-timeout -d 'Enable notification timeout or not' -xa "1 0"
complete -c mako -l output -d 'Show notifications on this output' -xa '(complete_outputs)'
complete -c mako -l layer -d 'Show notifications on this layer' -x
complete -c mako -l anchor -d 'Position on output to put notifications' -x

